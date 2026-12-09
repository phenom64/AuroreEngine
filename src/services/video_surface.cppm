/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <stdexcept>
#include <vector>

export module auroreengine:video_surface;

import :rhi;
import :utils;

namespace auroreengine {

namespace video_surface_detail {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
constexpr char vert_bytes[] = {
#embed "shaders/rhi_fullscreen.vert.spv"
};
constexpr char frag_bytes[] = {
#embed "shaders/video_surface.frag.spv"
};
#pragma clang diagnostic pop
constexpr auto vert_spv = convert<std::to_array(vert_bytes), std::uint32_t>();
constexpr auto frag_spv = convert<std::to_array(frag_bytes), std::uint32_t>();
} // namespace video_surface_detail

export enum class video_layout : std::uint8_t {
  rgba,    // one plane, 4 bytes per pixel
  yuv420p, // Y, U, V; chroma at half resolution
  nv12,    // Y, interleaved UV at half resolution
};

export struct video_plane {
  std::span<const std::uint8_t> bytes{};
  std::size_t stride{}; // bytes per row in `bytes`
  int width{};          // pixels
  int height{};
};

// YCbCr -> RGB coefficients (see ITU-R BT.601/709/2020).
export struct video_matrix {
  float kr{0.299F}, kb{0.114F};
  float y_offset{16.0F}, y_scale{1.0F / 219.0F}, chroma_scale{1.0F / 224.0F};
};

export struct video_picture {
  int width{}, height{};
  video_layout layout{video_layout::rgba};
  std::array<video_plane, 3> planes{};
  video_matrix matrix{};
};

// A decoded video frame as one sampled RGBA texture. Planar YUV is uploaded
// as R8 / RG8 planes and converted by a fragment pass (no compute), so the
// same path runs on GLES 3.2; RGBA frames are uploaded directly. The texture
// is sampled through an sRGB view in both cases.
export class video_surface {
public:
  // `wait_idle` runs before GPU resources are released or reallocated.
  video_surface(rhi::Device &device, std::function<void()> wait_idle)
      : device_(&device), wait_(std::move(wait_idle)) {}
  ~video_surface() {
    try { reset(); } catch (...) {}
  }
  video_surface(const video_surface &) = delete;
  video_surface &operator=(const video_surface &) = delete;

  // Records the upload (and conversion) outside any render pass. `slot`
  // picks one of `slots` staging buffers, one per frame in flight. Returns
  // the bytes copied to the GPU.
  std::size_t upload(rhi::CommandList &cmd, unsigned slot, unsigned slots, const video_picture &picture) {
    if (slots == 0 || slot >= slots) throw std::out_of_range("video_surface: staging slot out of range");
    if (picture.width <= 0 || picture.height <= 0) throw std::invalid_argument("video_surface: empty picture");
    const auto packing = pack_layout(picture);
    if (!output_ || picture.width != width_ || picture.height != height_ || picture.layout != layout_ ||
        staging_.size() != slots) {
      reset();
      allocate(picture, slots, packing.total);
    }
    auto &staging = staging_[slot];
    for (std::size_t i = 0; i < packing.count; ++i) {
      const auto &plane = picture.planes[i];
      const auto row = packing.row_bytes[i];
      if (plane.bytes.size() < plane.stride * static_cast<std::size_t>(plane.height - 1) + row)
        throw std::invalid_argument("video_surface: plane smaller than its stride x height");
      if (plane.stride == row) {
        staging.write(packing.offsets[i], plane.bytes.data(), row * static_cast<std::size_t>(plane.height));
      } else {
        for (int y = 0; y < plane.height; ++y)
          staging.write(packing.offsets[i] + static_cast<std::size_t>(y) * row,
                        plane.bytes.data() + static_cast<std::size_t>(y) * plane.stride, row);
      }
    }
    if (picture.layout == video_layout::rgba) {
      cmd.upload(output_, staging, {rhi::TextureUpload{}});
    } else {
      for (std::size_t i = 0; i < packing.count; ++i)
        cmd.upload(planes_[i], staging, {rhi::TextureUpload{.buffer_offset = packing.offsets[i]}});
      cmd.begin_pass(output_);
      cmd.bind_pipeline(pipeline_);
      cmd.bind_texture(0, planes_[0].ref(), sampler_);
      cmd.bind_texture(1, planes_[1].ref(), sampler_);
      cmd.bind_texture(2, planes_[picture.layout == video_layout::nv12 ? 1 : 2].ref(), sampler_);
      const Conversion push{picture.matrix.kr, picture.matrix.kb, picture.matrix.y_offset, picture.matrix.y_scale,
                            picture.matrix.chroma_scale, picture.layout == video_layout::nv12 ? 1u : 0u};
      cmd.push_constants(push);
      cmd.draw(3);
      cmd.end_pass();
    }
    ready_ = true;
    return packing.payload;
  }

  // Releases every GPU resource (after wait_idle when any exist).
  void reset() {
    if (output_ || !staging_.empty()) wait_();
    output_ = {};
    for (auto &plane : planes_) plane = {};
    staging_.clear();
    ready_ = false;
  }

  [[nodiscard]] rhi::TextureRef texture() const noexcept { return output_ ? output_.color() : rhi::TextureRef{}; }
  [[nodiscard]] const rhi::RenderTarget &target() const noexcept { return output_; }
  [[nodiscard]] int width() const noexcept { return width_; }
  [[nodiscard]] int height() const noexcept { return height_; }
  [[nodiscard]] video_layout layout() const noexcept { return layout_; }
  [[nodiscard]] bool ready() const noexcept { return ready_; }

  // Bytes per plane row and their offsets when tightly packed.
  struct packing {
    std::size_t count{};
    std::array<std::size_t, 3> row_bytes{}, offsets{};
    std::size_t total{};   // staging size (plane offsets 4-byte aligned)
    std::size_t payload{}; // pixel bytes actually copied
  };
  static packing pack_layout(const video_picture &p) {
    packing out;
    out.count = p.layout == video_layout::rgba ? 1 : p.layout == video_layout::nv12 ? 2 : 3;
    for (std::size_t i = 0; i < out.count; ++i) {
      const auto &plane = p.planes[i];
      const std::size_t bpp = p.layout == video_layout::rgba ? 4 : (p.layout == video_layout::nv12 && i == 1 ? 2 : 1);
      const int expected_w = i ? (p.width + 1) / 2 : p.width;
      const int expected_h = i ? (p.height + 1) / 2 : p.height;
      if (plane.width != expected_w || plane.height != expected_h)
        throw std::invalid_argument("video_surface: plane size does not match the picture layout");
      out.row_bytes[i] = bpp * static_cast<std::size_t>(plane.width);
      out.offsets[i] = out.total;
      out.total += out.row_bytes[i] * static_cast<std::size_t>(plane.height);
      out.payload += out.row_bytes[i] * static_cast<std::size_t>(plane.height);
      out.total = (out.total + 3) & ~std::size_t{3}; // copy offsets must be 4-byte aligned
    }
    return out;
  }

private:
  struct Conversion {
    float kr, kb, y_offset, y_scale, chroma_scale;
    std::uint32_t nv12;
  };

  void allocate(const video_picture &p, unsigned slots, std::size_t bytes) {
    width_ = p.width;
    height_ = p.height;
    layout_ = p.layout;
    const rhi::Extent2D extent{static_cast<std::uint32_t>(p.width), static_cast<std::uint32_t>(p.height)};
    const bool native = p.layout != video_layout::rgba;
    output_ = device_->create_render_target({
        .extent = extent,
        .color_format = rhi::PixelFormat::RGBA8Unorm,
        .color_load = rhi::LoadOp::DontCare,
        .sampled_format = rhi::PixelFormat::RGBA8Srgb,
        .color_usage = rhi::TextureUsageFlags(rhi::TextureUsage::TransferDst) | rhi::TextureUsage::TransferSrc,
        .debug_name = "Video Surface",
    });
    if (native) {
      if (!pipeline_) {
        sampler_ = device_->create_sampler(rhi::SamplerDesc::nearest_clamp());
        const auto tex = [](std::uint32_t b) {
          return rhi::BindingDesc{.binding = b, .type = rhi::BindingType::Texture, .stages = rhi::ShaderStage::Fragment};
        };
        pipeline_ = device_->create_pipeline({
            .vertex = {.spirv = video_surface_detail::vert_spv},
            .fragment = {.spirv = video_surface_detail::frag_spv},
            .bindings = {tex(0), tex(1), tex(2)},
            .push_constant_size = sizeof(Conversion),
            .push_constant_stages = rhi::ShaderStage::Fragment,
            .debug_name = "Video Surface YUV",
        });
      }
      const rhi::Extent2D chroma{(extent.width + 1) / 2, (extent.height + 1) / 2};
      planes_[0] = device_->create_texture({.extent = extent, .format = rhi::PixelFormat::R8Unorm, .debug_name = "Video Y"});
      if (p.layout == video_layout::nv12) {
        planes_[1] = device_->create_texture({.extent = chroma, .format = rhi::PixelFormat::RG8Unorm, .debug_name = "Video UV"});
      } else {
        planes_[1] = device_->create_texture({.extent = chroma, .format = rhi::PixelFormat::R8Unorm, .debug_name = "Video U"});
        planes_[2] = device_->create_texture({.extent = chroma, .format = rhi::PixelFormat::R8Unorm, .debug_name = "Video V"});
      }
    }
    staging_.clear();
    for (unsigned i = 0; i < slots; ++i)
      staging_.push_back(device_->create_buffer(bytes, rhi::BufferUsage::TransferSrc, rhi::MemoryHint::CpuToGpuMapped,
                                                "Video Staging"));
  }

  rhi::Device *device_;
  std::function<void()> wait_;
  rhi::Sampler sampler_;
  rhi::Pipeline pipeline_;
  rhi::RenderTarget output_;
  std::array<rhi::Texture, 3> planes_{};
  std::vector<rhi::Buffer> staging_;
  int width_{}, height_{};
  video_layout layout_{video_layout::rgba};
  bool ready_{false};
};

} // namespace auroreengine
