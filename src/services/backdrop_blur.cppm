/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <algorithm>
#include <array>
#include <cstdint>

export module auroreengine:backdrop_blur;

import :rhi;
import :utils;

namespace auroreengine {

namespace backdrop_blur_detail {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
constexpr char vert_bytes[] = {
#embed "shaders/rhi_fullscreen.vert.spv"
};
constexpr char frag_bytes[] = {
#embed "shaders/backdrop_blur.frag.spv"
};
#pragma clang diagnostic pop
constexpr auto vert_spv = convert<std::to_array(vert_bytes), std::uint32_t>();
constexpr auto frag_spv = convert<std::to_array(frag_bytes), std::uint32_t>();
} // namespace backdrop_blur_detail

// Full-frame backdrop blur as plain fragment passes (no compute, no storage
// images), so it runs on every backend. Radius r picks the level:
//   r <= 4  separable Gaussian at full resolution
//   r <= 8  2x2 down, Gaussian(r/2) at half, bilinear up
//   else    two 2x2 downs, Gaussian(r/4) at quarter, two bilinear ups
// The source is first copied into RGBA16F, so every pass filters in float.
export class backdrop_blur {
public:
  explicit backdrop_blur(rhi::Device &device) : device_(&device) {
    sampler_ = device.create_sampler(rhi::SamplerDesc::nearest_clamp());
    pipeline_ = device.create_pipeline({
        .vertex = {.spirv = backdrop_blur_detail::vert_spv},
        .fragment = {.spirv = backdrop_blur_detail::frag_spv},
        .bindings = {{.binding = 0, .type = rhi::BindingType::Texture, .stages = rhi::ShaderStage::Fragment}},
        .push_constant_size = sizeof(Push),
        .push_constant_stages = rhi::ShaderStage::Fragment,
        .debug_name = "Backdrop Blur",
    });
  }

  // Drops the targets; they are rebuilt at the next render() extent.
  void reset() noexcept { extent_ = {}; }

  // Records outside any render pass; `source` must be shader-readable. The
  // result stays valid until the next render() or reset().
  rhi::TextureRef render(rhi::CommandList &cmd, rhi::TextureRef source, rhi::Extent2D extent, int radius) {
    ensure_targets(extent);
    pass(cmd, full_[0], source, 0);
    if (radius <= 4) {
      pass(cmd, full_[1], full_[0].color(), 1, 0, radius);
      pass(cmd, full_[0], full_[1].color(), 1, 1, radius);
      return full_[0].color();
    }
    pass(cmd, half_[0], full_[0].color(), 2);
    if (radius <= 8) {
      const int r = std::max(1, radius / 2);
      pass(cmd, half_[1], half_[0].color(), 1, 0, r);
      pass(cmd, half_[0], half_[1].color(), 1, 1, r);
      upsample(cmd, full_[1], half_[0]);
      return full_[1].color();
    }
    pass(cmd, quarter_[0], half_[0].color(), 2);
    const int r = std::max(1, radius / 4);
    pass(cmd, quarter_[1], quarter_[0].color(), 1, 0, r);
    pass(cmd, quarter_[0], quarter_[1].color(), 1, 1, r);
    upsample(cmd, half_[1], quarter_[0]);
    upsample(cmd, full_[1], half_[1]);
    return full_[1].color();
  }

private:
  struct Push {
    std::array<std::int32_t, 4> params{};
    std::array<std::int32_t, 4> mode{};
  };

  void ensure_targets(rhi::Extent2D extent) {
    if (extent == extent_) return;
    extent_ = extent;
    const rhi::Extent2D half{std::max(1u, extent.width / 2), std::max(1u, extent.height / 2)};
    const rhi::Extent2D quarter{std::max(1u, half.width / 2), std::max(1u, half.height / 2)};
    const auto make = [&](rhi::Extent2D size, const char *name) {
      return device_->create_render_target({.extent = size, .color_format = rhi::PixelFormat::RGBA16F,
                                            .color_load = rhi::LoadOp::DontCare, .debug_name = name});
    };
    full_ = {make(extent, "Backdrop Blur Full A"), make(extent, "Backdrop Blur Full B")};
    half_ = {make(half, "Backdrop Blur Half A"), make(half, "Backdrop Blur Half B")};
    quarter_ = {make(quarter, "Backdrop Blur Quarter A"), make(quarter, "Backdrop Blur Quarter B")};
  }

  void upsample(rhi::CommandList &cmd, rhi::RenderTarget &dst, rhi::RenderTarget &src) {
    const auto e = dst.extent();
    pass(cmd, dst, src.color(), 3, 0, 0, static_cast<std::int32_t>(e.width), static_cast<std::int32_t>(e.height));
  }

  void pass(rhi::CommandList &cmd, rhi::RenderTarget &dst, rhi::TextureRef src, std::int32_t mode,
            std::int32_t axis = 0, std::int32_t radius = 0, std::int32_t out_w = 0, std::int32_t out_h = 0) {
    cmd.begin_pass(dst, {});
    cmd.bind_pipeline(pipeline_);
    cmd.bind_texture(0, src, sampler_);
    cmd.push_constants(Push{.params = {axis, radius, out_w, out_h}, .mode = {mode, 0, 0, 0}});
    cmd.draw(3);
    cmd.end_pass();
  }

  rhi::Device *device_;
  rhi::Sampler sampler_;
  rhi::Pipeline pipeline_;
  rhi::Extent2D extent_{};
  std::array<rhi::RenderTarget, 2> full_{}, half_{}, quarter_{};
};

} // namespace auroreengine
