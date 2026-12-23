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
#include <initializer_list>
#include <atomic>
#include <map>
#include <tuple>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(AUROREENGINE_BACKEND_GLES32)
#include "gles_loader.hpp"
#endif

// Thin compile-time render hardware interface. Clients describe pipelines,
// targets and resources with :rhi.types and record through CommandList; the
// backend (Vulkan or GLES 3.2 under AUROREENGINE_BACKEND_GLES32) owns
// every API object, descriptor, barrier and layout transition.
//
// Resource-state invariant (Vulkan): every sampled image rests in
// SHADER_READ_ONLY_OPTIMAL between operations. Uploads and render passes
// transition into and back out of that layout themselves, so clients never
// issue barriers.
export module auroreengine:rhi;

export import :rhi.types;
import :debug;
import :texture;
import :utils;

#if !defined(AUROREENGINE_BACKEND_GLES32)
import vulkan_hpp;
import vma;
#else
import spdlog;
#endif

namespace auroreengine::rhi {

#if !defined(AUROREENGINE_BACKEND_GLES32)

namespace detail {

constexpr vk::Format to_vk(PixelFormat f) {
  switch (f) {
  case PixelFormat::Undefined: return vk::Format::eUndefined;
  case PixelFormat::RGBA8Unorm: return vk::Format::eR8G8B8A8Unorm;
  case PixelFormat::RGBA8Srgb: return vk::Format::eR8G8B8A8Srgb;
  case PixelFormat::BGRA8Unorm: return vk::Format::eB8G8R8A8Unorm;
  case PixelFormat::BGRA8Srgb: return vk::Format::eB8G8R8A8Srgb;
  case PixelFormat::R8Unorm: return vk::Format::eR8Unorm;
  case PixelFormat::RG8Unorm: return vk::Format::eR8G8Unorm;
  case PixelFormat::R16F: return vk::Format::eR16Sfloat;
  case PixelFormat::RG16F: return vk::Format::eR16G16Sfloat;
  case PixelFormat::RGBA16F: return vk::Format::eR16G16B16A16Sfloat;
  case PixelFormat::R32F: return vk::Format::eR32Sfloat;
  case PixelFormat::RGBA32F: return vk::Format::eR32G32B32A32Sfloat;
  case PixelFormat::D32F: return vk::Format::eD32Sfloat;
  case PixelFormat::D24S8: return vk::Format::eD24UnormS8Uint;
  }
  return vk::Format::eUndefined;
}

constexpr PixelFormat from_vk(vk::Format f) {
  switch (f) {
  case vk::Format::eR8G8B8A8Unorm: return PixelFormat::RGBA8Unorm;
  case vk::Format::eR8G8B8A8Srgb: return PixelFormat::RGBA8Srgb;
  case vk::Format::eB8G8R8A8Unorm: return PixelFormat::BGRA8Unorm;
  case vk::Format::eB8G8R8A8Srgb: return PixelFormat::BGRA8Srgb;
  case vk::Format::eR8Unorm: return PixelFormat::R8Unorm;
  case vk::Format::eR8G8Unorm: return PixelFormat::RG8Unorm;
  case vk::Format::eR16Sfloat: return PixelFormat::R16F;
  case vk::Format::eR16G16Sfloat: return PixelFormat::RG16F;
  case vk::Format::eR16G16B16A16Sfloat: return PixelFormat::RGBA16F;
  case vk::Format::eR32Sfloat: return PixelFormat::R32F;
  case vk::Format::eR32G32B32A32Sfloat: return PixelFormat::RGBA32F;
  case vk::Format::eD32Sfloat: return PixelFormat::D32F;
  case vk::Format::eD24UnormS8Uint: return PixelFormat::D24S8;
  default: return PixelFormat::Undefined;
  }
}

constexpr vk::SampleCountFlagBits to_vk(SampleCount s) {
  switch (s) {
  case SampleCount::e1: return vk::SampleCountFlagBits::e1;
  case SampleCount::e2: return vk::SampleCountFlagBits::e2;
  case SampleCount::e4: return vk::SampleCountFlagBits::e4;
  case SampleCount::e8: return vk::SampleCountFlagBits::e8;
  }
  return vk::SampleCountFlagBits::e1;
}

constexpr SampleCount from_vk(vk::SampleCountFlagBits s) {
  switch (s) {
  case vk::SampleCountFlagBits::e2: return SampleCount::e2;
  case vk::SampleCountFlagBits::e4: return SampleCount::e4;
  case vk::SampleCountFlagBits::e8: return SampleCount::e8;
  default: return SampleCount::e1;
  }
}

constexpr vk::PresentModeKHR to_vk(PresentMode m) {
  switch (m) {
  case PresentMode::Immediate: return vk::PresentModeKHR::eImmediate;
  case PresentMode::Mailbox: return vk::PresentModeKHR::eMailbox;
  case PresentMode::Fifo: return vk::PresentModeKHR::eFifo;
  case PresentMode::FifoRelaxed: return vk::PresentModeKHR::eFifoRelaxed;
  }
  return vk::PresentModeKHR::eFifo;
}

constexpr vk::BlendFactor to_vk(BlendFactor f) {
  switch (f) {
  case BlendFactor::Zero: return vk::BlendFactor::eZero;
  case BlendFactor::One: return vk::BlendFactor::eOne;
  case BlendFactor::SrcColor: return vk::BlendFactor::eSrcColor;
  case BlendFactor::OneMinusSrcColor: return vk::BlendFactor::eOneMinusSrcColor;
  case BlendFactor::DstColor: return vk::BlendFactor::eDstColor;
  case BlendFactor::OneMinusDstColor: return vk::BlendFactor::eOneMinusDstColor;
  case BlendFactor::SrcAlpha: return vk::BlendFactor::eSrcAlpha;
  case BlendFactor::OneMinusSrcAlpha: return vk::BlendFactor::eOneMinusSrcAlpha;
  case BlendFactor::DstAlpha: return vk::BlendFactor::eDstAlpha;
  case BlendFactor::OneMinusDstAlpha: return vk::BlendFactor::eOneMinusDstAlpha;
  case BlendFactor::ConstantColor: return vk::BlendFactor::eConstantColor;
  case BlendFactor::OneMinusConstantColor: return vk::BlendFactor::eOneMinusConstantColor;
  }
  return vk::BlendFactor::eOne;
}

constexpr vk::BlendOp to_vk(BlendOp o) {
  switch (o) {
  case BlendOp::Add: return vk::BlendOp::eAdd;
  case BlendOp::Subtract: return vk::BlendOp::eSubtract;
  case BlendOp::ReverseSubtract: return vk::BlendOp::eReverseSubtract;
  case BlendOp::Min: return vk::BlendOp::eMin;
  case BlendOp::Max: return vk::BlendOp::eMax;
  }
  return vk::BlendOp::eAdd;
}

constexpr vk::CompareOp to_vk(CompareOp c) {
  switch (c) {
  case CompareOp::Never: return vk::CompareOp::eNever;
  case CompareOp::Less: return vk::CompareOp::eLess;
  case CompareOp::Equal: return vk::CompareOp::eEqual;
  case CompareOp::LessOrEqual: return vk::CompareOp::eLessOrEqual;
  case CompareOp::Greater: return vk::CompareOp::eGreater;
  case CompareOp::NotEqual: return vk::CompareOp::eNotEqual;
  case CompareOp::GreaterOrEqual: return vk::CompareOp::eGreaterOrEqual;
  case CompareOp::Always: return vk::CompareOp::eAlways;
  }
  return vk::CompareOp::eAlways;
}

constexpr vk::PrimitiveTopology to_vk(Topology t) {
  switch (t) {
  case Topology::TriangleList: return vk::PrimitiveTopology::eTriangleList;
  case Topology::TriangleStrip: return vk::PrimitiveTopology::eTriangleStrip;
  case Topology::LineList: return vk::PrimitiveTopology::eLineList;
  case Topology::LineStrip: return vk::PrimitiveTopology::eLineStrip;
  case Topology::PointList: return vk::PrimitiveTopology::ePointList;
  }
  return vk::PrimitiveTopology::eTriangleList;
}

constexpr vk::CullModeFlags to_vk(CullMode c) {
  switch (c) {
  case CullMode::None: return vk::CullModeFlagBits::eNone;
  case CullMode::Front: return vk::CullModeFlagBits::eFront;
  case CullMode::Back: return vk::CullModeFlagBits::eBack;
  }
  return vk::CullModeFlagBits::eNone;
}

constexpr vk::Filter to_vk(Filter f) {
  return f == Filter::Nearest ? vk::Filter::eNearest : vk::Filter::eLinear;
}
constexpr vk::SamplerMipmapMode to_vk(MipmapMode m) {
  return m == MipmapMode::Nearest ? vk::SamplerMipmapMode::eNearest : vk::SamplerMipmapMode::eLinear;
}
constexpr vk::SamplerAddressMode to_vk(AddressMode a) {
  switch (a) {
  case AddressMode::Repeat: return vk::SamplerAddressMode::eRepeat;
  case AddressMode::MirroredRepeat: return vk::SamplerAddressMode::eMirroredRepeat;
  case AddressMode::ClampToEdge: return vk::SamplerAddressMode::eClampToEdge;
  case AddressMode::ClampToBorder: return vk::SamplerAddressMode::eClampToBorder;
  }
  return vk::SamplerAddressMode::eClampToEdge;
}

constexpr vk::Format to_vk(VertexFormat f) {
  switch (f) {
  case VertexFormat::Float: return vk::Format::eR32Sfloat;
  case VertexFormat::Float2: return vk::Format::eR32G32Sfloat;
  case VertexFormat::Float3: return vk::Format::eR32G32B32Sfloat;
  case VertexFormat::Float4: return vk::Format::eR32G32B32A32Sfloat;
  case VertexFormat::UByte4Norm: return vk::Format::eR8G8B8A8Unorm;
  case VertexFormat::UShort2Norm: return vk::Format::eR16G16Unorm;
  case VertexFormat::UInt: return vk::Format::eR32Uint;
  case VertexFormat::UInt2: return vk::Format::eR32G32Uint;
  case VertexFormat::Int: return vk::Format::eR32Sint;
  case VertexFormat::Int2: return vk::Format::eR32G32Sint;
  }
  return vk::Format::eR32Sfloat;
}

constexpr vk::ShaderStageFlags to_vk(ShaderStageFlags s) {
  vk::ShaderStageFlags out{};
  if (s.has(ShaderStage::Vertex)) out |= vk::ShaderStageFlagBits::eVertex;
  if (s.has(ShaderStage::Fragment)) out |= vk::ShaderStageFlagBits::eFragment;
  if (s.has(ShaderStage::Compute)) out |= vk::ShaderStageFlagBits::eCompute;
  return out;
}

constexpr vk::DescriptorType to_vk(BindingType t) {
  switch (t) {
  case BindingType::UniformBuffer: return vk::DescriptorType::eUniformBuffer;
  case BindingType::StorageBuffer: return vk::DescriptorType::eStorageBuffer;
  case BindingType::Texture: return vk::DescriptorType::eCombinedImageSampler;
  }
  return vk::DescriptorType::eCombinedImageSampler;
}

constexpr vk::BufferUsageFlags to_vk(BufferUsageFlags u) {
  vk::BufferUsageFlags out{};
  if (u.has(BufferUsage::Vertex)) out |= vk::BufferUsageFlagBits::eVertexBuffer;
  if (u.has(BufferUsage::Index)) out |= vk::BufferUsageFlagBits::eIndexBuffer;
  if (u.has(BufferUsage::Uniform)) out |= vk::BufferUsageFlagBits::eUniformBuffer;
  if (u.has(BufferUsage::Storage)) out |= vk::BufferUsageFlagBits::eStorageBuffer;
  if (u.has(BufferUsage::TransferSrc)) out |= vk::BufferUsageFlagBits::eTransferSrc;
  if (u.has(BufferUsage::TransferDst)) out |= vk::BufferUsageFlagBits::eTransferDst;
  return out;
}

constexpr vk::ImageUsageFlags to_vk(TextureUsageFlags u) {
  vk::ImageUsageFlags out{};
  if (u.has(TextureUsage::Sampled)) out |= vk::ImageUsageFlagBits::eSampled;
  if (u.has(TextureUsage::ColorAttachment)) out |= vk::ImageUsageFlagBits::eColorAttachment;
  if (u.has(TextureUsage::DepthAttachment)) out |= vk::ImageUsageFlagBits::eDepthStencilAttachment;
  if (u.has(TextureUsage::TransferSrc)) out |= vk::ImageUsageFlagBits::eTransferSrc;
  if (u.has(TextureUsage::TransferDst)) out |= vk::ImageUsageFlagBits::eTransferDst;
  if (u.has(TextureUsage::TransientMsaa)) out |= vk::ImageUsageFlagBits::eTransientAttachment;
  if (u.has(TextureUsage::Storage)) out |= vk::ImageUsageFlagBits::eStorage;
  return out;
}

constexpr vk::ComponentMapping to_vk(Swizzle s) {
  using C = vk::ComponentSwizzle;
  switch (s) {
  case Swizzle::Identity: return {};
  case Swizzle::RRR1: return {C::eR, C::eR, C::eR, C::eOne};
  case Swizzle::RRRR: return {C::eR, C::eR, C::eR, C::eR};
  }
  return {};
}

constexpr vk::ImageAspectFlags aspects_of(PixelFormat f) {
  if (f == PixelFormat::D24S8)
    return vk::ImageAspectFlagBits::eDepth | vk::ImageAspectFlagBits::eStencil;
  if (f == PixelFormat::D32F) return vk::ImageAspectFlagBits::eDepth;
  return vk::ImageAspectFlagBits::eColor;
}

constexpr vk::AttachmentLoadOp to_vk(LoadOp op) {
  switch (op) {
  case LoadOp::Load: return vk::AttachmentLoadOp::eLoad;
  case LoadOp::Clear: return vk::AttachmentLoadOp::eClear;
  case LoadOp::DontCare: return vk::AttachmentLoadOp::eDontCare;
  }
  return vk::AttachmentLoadOp::eDontCare;
}
constexpr vk::AttachmentStoreOp to_vk(StoreOp op) {
  return op == StoreOp::Store ? vk::AttachmentStoreOp::eStore : vk::AttachmentStoreOp::eDontCare;
}

} // namespace detail

export class Device;
export class CommandList;
export class Pipeline;
export class RenderTarget;
export class Texture;

// Non-owning identity of a render-pass layout. Pipelines compile one variant
// per PassRef they are drawn in (or are prepared for ahead of time).
export class PassRef {
public:
  PassRef() = default;
  [[nodiscard]] SampleCount samples() const noexcept { return samples_; }
  [[nodiscard]] bool has_depth() const noexcept { return depth_; }
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(pass_); }
  bool operator==(const PassRef &o) const noexcept { return key() == o.key(); }

private:
  PassRef(vk::RenderPass pass, SampleCount samples, bool depth, std::uint64_t id = 0)
      : pass_(pass), samples_(samples), depth_(depth), id_(id) {}
  // Drivers may reuse a destroyed render pass's handle, so RHI-created passes
  // carry a process-unique id and every variant key includes the layout.
  using Key = std::tuple<vk::RenderPass, std::uint64_t, SampleCount, bool>;
  [[nodiscard]] Key key() const noexcept { return {pass_, id_, samples_, depth_}; }
  static std::uint64_t next_id() noexcept {
    static std::atomic<std::uint64_t> counter{0};
    return ++counter;
  }
  vk::RenderPass pass_{};
  SampleCount samples_{SampleCount::e1};
  bool depth_{false};
  std::uint64_t id_{0};
  friend class Pipeline;
  friend class CommandList;
  friend class RenderTarget;
  friend class PresentTarget;
  friend class Device;
  friend struct interop_access;
};

// Non-owning view of a sampled texture.
export class TextureRef {
public:
  TextureRef() = default;
  [[nodiscard]] PixelFormat format() const noexcept { return format_; }
  [[nodiscard]] Extent2D extent() const noexcept { return extent_; }
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(view_); }
  bool operator==(const TextureRef &o) const noexcept { return view_ == o.view_; }

private:
  TextureRef(vk::ImageView view, PixelFormat format, Extent2D extent)
      : view_(view), format_(format), extent_(extent) {}
  vk::ImageView view_{};
  PixelFormat format_{PixelFormat::Undefined};
  Extent2D extent_{};
  friend class CommandList;
  friend class Texture;
  friend class RenderTarget;
  friend struct interop_access;
};

export class Buffer {
public:
  Buffer() = default;
  Buffer(const Buffer &) = delete;
  Buffer &operator=(const Buffer &) = delete;
  Buffer(Buffer &&o) noexcept { *this = std::move(o); }
  Buffer &operator=(Buffer &&o) noexcept {
    if (this != &o) {
      reset();
      allocator_ = o.allocator_;
      buffer_ = std::exchange(o.buffer_, nullptr);
      allocation_ = std::exchange(o.allocation_, nullptr);
      mapped_ = std::exchange(o.mapped_, nullptr);
      size_ = std::exchange(o.size_, 0);
    }
    return *this;
  }
  ~Buffer() { reset(); }

  [[nodiscard]] std::size_t size() const noexcept { return size_; }
  [[nodiscard]] void *mapped() const noexcept { return mapped_; }
  [[nodiscard]] std::span<std::byte> bytes() const noexcept {
    return {static_cast<std::byte *>(mapped_), mapped_ ? size_ : 0};
  }
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(buffer_); }

  void write(std::size_t offset, const void *data, std::size_t size) {
    if (!mapped_) throw std::logic_error("rhi::Buffer::write on an unmapped buffer");
    if (offset + size > size_) throw std::out_of_range("rhi::Buffer::write out of range");
    std::memcpy(static_cast<std::byte *>(mapped_) + offset, data, size);
    allocator_.flushAllocation(allocation_, offset, size); // no-op on coherent memory
  }
  void flush(std::size_t offset = 0, std::size_t size = 0) {
    if (!allocation_) return;
    allocator_.flushAllocation(allocation_, offset, size ? size : vk::WholeSize);
  }
  // Makes GPU writes (read_back) visible to mapped() reads.
  void invalidate() { if (allocation_) allocator_.invalidateAllocation(allocation_, 0, vk::WholeSize); }
  template <typename T> void write(const T &value, std::size_t offset = 0) {
    write(offset, &value, sizeof(T));
  }

  void reset() noexcept {
    if (buffer_ && allocation_) {
      if (mapped_) allocator_.unmapMemory(allocation_);
      allocator_.destroyBuffer(buffer_, allocation_);
    }
    buffer_ = nullptr;
    allocation_ = nullptr;
    mapped_ = nullptr;
    size_ = 0;
  }

private:
  vma::Allocator allocator_{};
  vk::Buffer buffer_{};
  vma::Allocation allocation_{};
  void *mapped_{};
  std::size_t size_{};
  friend class Device;
  friend class CommandList;
  friend struct interop_access;
};

export class Sampler {
public:
  Sampler() = default;
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(sampler_); }

private:
  vk::UniqueSampler sampler_{};
  friend class Device;
  friend class CommandList;
  friend struct interop_access;
};

export struct TextureDesc {
  Extent2D extent{};
  PixelFormat format{PixelFormat::RGBA8Unorm};
  TextureUsageFlags usage{TextureUsageFlags(TextureUsage::Sampled) | TextureUsage::TransferDst};
  SampleCount samples{SampleCount::e1};
  std::uint32_t mip_levels{1}; // 0 = full chain down to 1x1
  bool cube{false};
  Swizzle swizzle{Swizzle::Identity};
  // Format of the sampled view when it differs from the storage format
  // (RGBA8Unorm storage read through an RGBA8Srgb view, say).
  PixelFormat view_format{PixelFormat::Undefined};
  std::string debug_name{};
};

export constexpr std::uint32_t full_mip_count(Extent2D e) {
  std::uint32_t levels = 1;
  for (std::uint32_t m = std::max(e.width, e.height); m > 1; m >>= 1) ++levels;
  return levels;
}

// Owning device texture (2D or cube). Sampled textures rest in
// SHADER_READ_ONLY_OPTIMAL once their first upload/render completes.
export class Texture {
public:
  Texture() = default;
  Texture(const Texture &) = delete;
  Texture &operator=(const Texture &) = delete;
  Texture(Texture &&o) noexcept { *this = std::move(o); }
  Texture &operator=(Texture &&o) noexcept {
    if (this != &o) {
      reset();
      allocator_ = o.allocator_;
      image_ = std::exchange(o.image_, nullptr);
      allocation_ = std::exchange(o.allocation_, nullptr);
      view_ = std::move(o.view_);
      desc_ = std::move(o.desc_);
      layout_ = o.layout_;
    }
    return *this;
  }
  ~Texture() { reset(); }

  [[nodiscard]] TextureRef ref() const noexcept { return TextureRef(view_.get(), desc_.format, desc_.extent); }
  [[nodiscard]] Extent2D extent() const noexcept { return desc_.extent; }
  [[nodiscard]] PixelFormat format() const noexcept { return desc_.format; }
  [[nodiscard]] const TextureDesc &desc() const noexcept { return desc_; }
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(image_); }

  void reset() noexcept {
    view_.reset();
    if (image_ && allocation_) allocator_.destroyImage(image_, allocation_);
    image_ = nullptr;
    allocation_ = nullptr;
  }

private:
  vma::Allocator allocator_{};
  vk::Image image_{};
  vma::Allocation allocation_{};
  vk::UniqueImageView view_{};
  TextureDesc desc_{};
  vk::ImageLayout layout_{vk::ImageLayout::eUndefined};
  friend class Device;
  friend class CommandList;
  friend class RenderTarget;
  friend struct interop_access;
};

export struct RenderTargetDesc {
  Extent2D extent{};
  PixelFormat color_format{PixelFormat::RGBA8Unorm};
  PixelFormat depth_format{PixelFormat::Undefined};
  // >1 renders into a transient multisampled attachment that resolves into
  // the sampled single-sample color texture at the end of the pass.
  SampleCount samples{SampleCount::e1};
  LoadOp color_load{LoadOp::Clear};
  LoadOp depth_load{LoadOp::Clear};
  // Sampled view format of the color texture, when it differs (see TextureDesc).
  PixelFormat sampled_format{PixelFormat::Undefined};
  // Extra color usage, e.g. TransferDst to upload into the target directly.
  TextureUsageFlags color_usage{};
  // With depth_format: allocate the depth image only on ensure_depth(); until
  // then only the color pass can begin.
  bool depth_on_demand{false};
  std::string debug_name{};
};

// Offscreen color (+ optional depth) target whose color texture is sampled
// after the pass. One render pass, one framebuffer, no client barriers.
export class RenderTarget {
public:
  RenderTarget() = default;
  RenderTarget(RenderTarget &&) noexcept = default;
  RenderTarget &operator=(RenderTarget &&) noexcept = default;

  // The pass with depth when the target has a depth format, else color only.
  [[nodiscard]] PassRef pass() const noexcept { return depth_pass_ ? depth_pass() : color_pass(); }
  [[nodiscard]] PassRef color_pass() const noexcept { return PassRef(pass_.get(), desc_.samples, false, pass_id_); }
  [[nodiscard]] PassRef depth_pass() const noexcept { return PassRef(depth_pass_.get(), desc_.samples, true, depth_pass_id_); }
  [[nodiscard]] bool depth_ready() const noexcept { return static_cast<bool>(depth_framebuffer_); }
  [[nodiscard]] TextureRef color() const noexcept { return color_.ref(); }
  [[nodiscard]] Extent2D extent() const noexcept { return desc_.extent; }
  [[nodiscard]] const RenderTargetDesc &desc() const noexcept { return desc_; }
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(framebuffer_); }

private:
  RenderTargetDesc desc_{};
  Texture color_{};
  Texture msaa_{};
  Texture depth_{};
  vk::UniqueImageView attachment_view_{}; // storage-format view when sampled_format differs
  vk::UniqueImageView msaa_alias_view_{}; // MSAA image in sampled_format, for a shared present pass
  vk::UniqueRenderPass pass_{};            // color (+ resolve)
  vk::UniqueRenderPass depth_pass_{};      // color (+ resolve) + depth
  vk::UniqueFramebuffer framebuffer_{};
  vk::UniqueFramebuffer depth_framebuffer_{};
  std::uint64_t pass_id_{0}, depth_pass_id_{0};
  friend class Device;
  friend class CommandList;
  friend struct interop_access;
};

export struct PresentTargetDesc {
  SampleCount samples{SampleCount::e1};
  // Reuse this target's multisampled image instead of allocating another
  // (same extent and samples; it must have been created with a sampled_format
  // matching the presentation format).
  const RenderTarget *share_msaa{nullptr};
  std::string debug_name{};
};

// The window's presentation images as a render target: one framebuffer per
// image, an optional MSAA attachment resolving into the image, which leaves
// the pass ready for presentation (or the window's readback).
export class PresentTarget {
public:
  PresentTarget() = default;
  PresentTarget(PresentTarget &&) noexcept = default;
  PresentTarget &operator=(PresentTarget &&) noexcept = default;

  [[nodiscard]] PassRef pass() const noexcept { return PassRef(pass_.get(), desc_.samples, false, pass_id_); }
  [[nodiscard]] Extent2D extent() const noexcept { return extent_; }
  [[nodiscard]] std::uint32_t image_count() const noexcept { return static_cast<std::uint32_t>(framebuffers_.size()); }
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(pass_); }

private:
  PresentTargetDesc desc_{};
  Extent2D extent_{};
  vk::Format format_{};
  vk::ImageLayout final_layout_{};
  Texture msaa_{};
  vk::UniqueRenderPass pass_{};
  std::vector<vk::UniqueFramebuffer> framebuffers_{};
  std::uint64_t pass_id_{0};
  friend class CommandList;
  friend struct interop_access;
};

export struct PipelineDesc {
  ShaderBlob vertex{};
  ShaderBlob fragment{};
  std::vector<VertexBinding> vertex_bindings{};
  std::vector<VertexAttribute> vertex_attributes{};
  std::vector<BindingDesc> bindings{};
  std::uint32_t push_constant_size{0};
  ShaderStageFlags push_constant_stages{kGraphicsStages};
  Topology topology{Topology::TriangleList};
  bool primitive_restart{false};
  CullMode cull{CullMode::None};
  FrontFace front_face{FrontFace::CounterClockwise};
  bool depth_test{false};
  bool depth_write{false};
  CompareOp depth_compare{CompareOp::LessOrEqual};
  BlendState blend{};
  std::string debug_name{};
};

// Graphics pipeline. Variants are compiled per PassRef on first use, or
// eagerly through prepare() to keep compilation off the frame path.
export class Pipeline {
public:
  Pipeline() = default;
  Pipeline(Pipeline &&) noexcept = default;
  Pipeline &operator=(Pipeline &&) noexcept = default;

  void prepare(std::span<const PassRef> passes) {
    for (const auto &p : passes) variant(p);
  }
  void prepare(std::initializer_list<PassRef> passes) {
    prepare(std::span<const PassRef>(passes.begin(), passes.size()));
  }
  [[nodiscard]] bool prepared_for(PassRef p) const noexcept { return variants_.contains(p.key()); }
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(layout_); }
  [[nodiscard]] const PipelineDesc &desc() const noexcept { return desc_; }

private:
  vk::Pipeline variant(PassRef pass);

  vk::Device device_{};
  vk::PipelineCache cache_{};
  PipelineDesc desc_{};
  vk::UniqueShaderModule vertex_{};
  vk::UniqueShaderModule fragment_{};
  vk::UniqueDescriptorSetLayout set_layout_{};
  vk::UniquePipelineLayout layout_{};
  std::map<PassRef::Key, vk::UniquePipeline> variants_{};
  std::uint32_t max_binding_{0};
  friend class Device;
  friend class CommandList;
};

vk::Pipeline Pipeline::variant(PassRef pass) {
  if (!pass) throw std::logic_error("rhi::Pipeline '" + desc_.debug_name + "' used outside a render pass");
  if (auto it = variants_.find(pass.key()); it != variants_.end()) return it->second.get();

  const std::array stages{
      vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex, vertex_.get(), desc_.vertex.entry),
      vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, fragment_.get(), desc_.fragment.entry),
  };
  std::vector<vk::VertexInputBindingDescription> vbinds;
  vbinds.reserve(desc_.vertex_bindings.size());
  for (const auto &b : desc_.vertex_bindings)
    vbinds.emplace_back(b.binding, b.stride, b.per_instance ? vk::VertexInputRate::eInstance : vk::VertexInputRate::eVertex);
  std::vector<vk::VertexInputAttributeDescription> vattrs;
  vattrs.reserve(desc_.vertex_attributes.size());
  for (const auto &a : desc_.vertex_attributes)
    vattrs.emplace_back(a.location, a.binding, detail::to_vk(a.format), a.offset);

  const vk::PipelineVertexInputStateCreateInfo vertex_input({}, vbinds, vattrs);
  const vk::PipelineInputAssemblyStateCreateInfo input_assembly({}, detail::to_vk(desc_.topology), desc_.primitive_restart);
  const vk::Viewport empty_viewport{};
  const vk::Rect2D empty_scissor{};
  const vk::PipelineViewportStateCreateInfo viewport_state({}, empty_viewport, empty_scissor);
  const vk::PipelineRasterizationStateCreateInfo rasterization(
      {}, false, false, vk::PolygonMode::eFill, detail::to_vk(desc_.cull),
      desc_.front_face == FrontFace::CounterClockwise ? vk::FrontFace::eCounterClockwise : vk::FrontFace::eClockwise,
      false, 0.0F, 0.0F, 0.0F, 1.0F);
  const vk::PipelineMultisampleStateCreateInfo multisample({}, detail::to_vk(pass.samples()));
  const vk::PipelineDepthStencilStateCreateInfo depth_stencil(
      {}, desc_.depth_test, desc_.depth_write, detail::to_vk(desc_.depth_compare));

  const auto &b = desc_.blend;
  vk::PipelineColorBlendAttachmentState attachment(
      b.enable, detail::to_vk(b.src_color), detail::to_vk(b.dst_color), detail::to_vk(b.color_op),
      detail::to_vk(b.src_alpha), detail::to_vk(b.dst_alpha), detail::to_vk(b.alpha_op),
      vk::ColorComponentFlags(static_cast<vk::ColorComponentFlags::MaskType>(b.write_mask.bits)));
  const vk::PipelineColorBlendStateCreateInfo color_blend({}, false, vk::LogicOp::eClear, attachment);
  const std::array dynamic_states{vk::DynamicState::eViewport, vk::DynamicState::eScissor};
  const vk::PipelineDynamicStateCreateInfo dynamic({}, dynamic_states);

  const vk::GraphicsPipelineCreateInfo info(
      {}, stages, &vertex_input, &input_assembly, nullptr, &viewport_state, &rasterization,
      &multisample, &depth_stencil, &color_blend, &dynamic, layout_.get(), pass.pass_);
  auto result = device_.createGraphicsPipelineUnique(cache_, info);
  if (result.result != vk::Result::eSuccess)
    throw std::runtime_error("rhi: failed to create pipeline '" + desc_.debug_name + "'");
  auroreengine::debugName(device_, result.value.get(), desc_.debug_name);
  auto handle = result.value.get();
  variants_.emplace(pass.key(), std::move(result.value));
  return handle;
}

// Per-frame transient descriptor allocation. Pools for a frame slot are reset
// once that slot's in-flight fence has been waited (Device::begin_frame).
class DescriptorArena {
public:
  static constexpr std::uint32_t kSetsPerPool = 256;

  void init(vk::Device device, std::uint32_t slots) {
    device_ = device;
    slots_.clear();
    slots_.resize(slots);
  }
  void begin_frame(std::uint32_t slot) {
    current_ = slot % static_cast<std::uint32_t>(slots_.size());
    auto &s = slots_[current_];
    for (auto &p : s.pools) device_.resetDescriptorPool(p.get());
    s.cursor = 0;
  }
  vk::DescriptorSet allocate(vk::DescriptorSetLayout layout) {
    auto &s = slots_[current_];
    for (;;) {
      if (s.cursor == s.pools.size()) s.pools.push_back(make_pool());
      vk::DescriptorSet set{};
      const vk::DescriptorSetAllocateInfo info(s.pools[s.cursor].get(), 1, &layout);
      const auto r = device_.allocateDescriptorSets(&info, &set);
      if (r == vk::Result::eSuccess) return set;
      if (r != vk::Result::eErrorOutOfPoolMemory && r != vk::Result::eErrorFragmentedPool)
        throw std::runtime_error("rhi: descriptor allocation failed: " + vk::to_string(r));
      ++s.cursor;
    }
  }

private:
  vk::UniqueDescriptorPool make_pool() const {
    const std::array sizes{
        vk::DescriptorPoolSize(vk::DescriptorType::eCombinedImageSampler, kSetsPerPool * 4),
        vk::DescriptorPoolSize(vk::DescriptorType::eUniformBuffer, kSetsPerPool * 2),
        vk::DescriptorPoolSize(vk::DescriptorType::eStorageBuffer, kSetsPerPool),
    };
    return device_.createDescriptorPoolUnique(vk::DescriptorPoolCreateInfo({}, kSetsPerPool, sizes));
  }
  struct Slot {
    std::vector<vk::UniqueDescriptorPool> pools;
    std::size_t cursor{0};
  };
  vk::Device device_{};
  std::vector<Slot> slots_{};
  std::uint32_t current_{0};
};

// Per-frame transient upload memory (uniforms, small dynamic vertex data).
// Largest single transient upload (bind_*_data).
export constexpr std::size_t kTransientChunkSize = 256 * 1024;

// Chunks for a frame slot are recycled once that slot's fence completes.
class TransientRing {
public:
  static constexpr std::size_t kChunkSize = kTransientChunkSize;

  struct Slice {
    vk::Buffer buffer{};
    std::size_t offset{};
    std::byte *ptr{};
  };

  void init(vma::Allocator allocator, vk::Device device, std::uint32_t slots, std::size_t alignment) {
    allocator_ = allocator;
    device_ = device;
    alignment_ = std::max<std::size_t>(alignment, 16);
    slots_.clear();
    slots_.resize(slots);
  }
  void begin_frame(std::uint32_t slot) {
    current_ = slot % static_cast<std::uint32_t>(slots_.size());
    auto &s = slots_[current_];
    s.chunk = 0;
    s.used = 0;
  }
  Slice allocate(std::size_t size) {
    if (size > kChunkSize) throw std::length_error("rhi: transient allocation exceeds the chunk size");
    auto &s = slots_[current_];
    std::size_t offset = (s.used + alignment_ - 1) / alignment_ * alignment_;
    if (s.chunk < s.chunks.size() && offset + size > kChunkSize) {
      ++s.chunk;
      offset = 0;
    }
    if (s.chunk == s.chunks.size()) {
      s.chunks.push_back(make_chunk());
      offset = 0;
    }
    s.used = offset + size;
    auto &c = s.chunks[s.chunk];
    return {c.buffer, offset, static_cast<std::byte *>(c.mapped) + offset};
  }
  void flush() {
    auto &s = slots_[current_];
    for (std::size_t i = 0; i <= s.chunk && i < s.chunks.size(); ++i)
      allocator_.flushAllocation(s.chunks[i].allocation, 0, vk::WholeSize);
  }
  ~TransientRing() {
    for (auto &s : slots_)
      for (auto &c : s.chunks) {
        allocator_.unmapMemory(c.allocation);
        allocator_.destroyBuffer(c.buffer, c.allocation);
      }
  }

private:
  struct Chunk {
    vk::Buffer buffer{};
    vma::Allocation allocation{};
    void *mapped{};
  };
  Chunk make_chunk() const {
    Chunk c;
    const vk::BufferCreateInfo info({}, kChunkSize,
                                    vk::BufferUsageFlagBits::eUniformBuffer | vk::BufferUsageFlagBits::eStorageBuffer |
                                        vk::BufferUsageFlagBits::eVertexBuffer | vk::BufferUsageFlagBits::eIndexBuffer,
                                    vk::SharingMode::eExclusive);
    std::tie(c.buffer, c.allocation) = allocator_.createBuffer(info, vma::AllocationCreateInfo({}, vma::MemoryUsage::eCpuToGpu));
    c.mapped = allocator_.mapMemory(c.allocation);
    auroreengine::debugName(device_, c.buffer, "AuroreEngine RHI Transient Ring");
    return c;
  }
  struct Slot {
    std::vector<Chunk> chunks;
    std::size_t chunk{0};
    std::size_t used{0};
  };
  vma::Allocator allocator_{};
  vk::Device device_{};
  std::size_t alignment_{256};
  std::vector<Slot> slots_{};
  std::uint32_t current_{0};
};

// Command recording. Owns no API objects: wraps the frame's command buffer.
// Resource bindings are staged and flushed as one descriptor set per draw
// when they changed since the previous draw.
export class CommandList {
public:
  static constexpr std::uint32_t kMaxBindings = 16;

  // `with_depth` selects the target's depth pass (when it has one); a
  // depth_on_demand target needs Device::ensure_depth() first.
  void begin_pass(RenderTarget &target, std::span<const ClearValue> clears = {}, bool with_depth = true) {
    if (pass_) throw std::logic_error("rhi::CommandList::begin_pass while a pass is active");
    std::array<vk::ClearValue, 3> values{};
    std::uint32_t count = 0;
    const bool msaa = target.desc_.samples != SampleCount::e1;
    const bool depth = with_depth && target.depth_pass_;
    if (depth && !target.depth_framebuffer_)
      throw std::logic_error("rhi: depth pass of '" + target.desc_.debug_name + "' begun before ensure_depth()");
    const auto color_clear = clears.empty() ? ClearValue{} : clears[0];
    values[count++].color = vk::ClearColorValue(color_clear.color.f32);
    if (msaa) values[count++].color = vk::ClearColorValue(color_clear.color.f32);
    if (depth) {
      const auto d = clears.size() > 1 ? clears[1] : ClearValue::depth_stencil();
      values[count++].depthStencil = vk::ClearDepthStencilValue(d.depth_value, d.stencil_value);
    }
    cmd_.beginRenderPass(vk::RenderPassBeginInfo(depth ? target.depth_pass_.get() : target.pass_.get(),
                                                 depth ? target.depth_framebuffer_.get() : target.framebuffer_.get(),
                                                 vk::Rect2D({0, 0}, {target.desc_.extent.width, target.desc_.extent.height}),
                                                 count, values.data()),
                         vk::SubpassContents::eInline);
    target.color_.layout_ = vk::ImageLayout::eShaderReadOnlyOptimal;
    pass_ = depth ? target.depth_pass() : target.color_pass();
    extent_ = target.desc_.extent;
    owns_pass_ = true;
    pipeline_ = nullptr;
    set_viewport_scissor(extent_);
  }

  void begin_pass(PresentTarget &target, std::uint32_t image, ClearValue clear = {}) {
    if (pass_) throw std::logic_error("rhi::CommandList::begin_pass while a pass is active");
    if (image >= target.framebuffers_.size()) throw std::out_of_range("rhi: present image index out of range");
    const std::array<vk::ClearValue, 2> values{vk::ClearColorValue(clear.color.f32), vk::ClearColorValue(clear.color.f32)};
    cmd_.beginRenderPass(vk::RenderPassBeginInfo(target.pass_.get(), target.framebuffers_[image].get(),
                                                 vk::Rect2D({0, 0}, {target.extent_.width, target.extent_.height}),
                                                 target.desc_.samples != SampleCount::e1 ? 2u : 1u, values.data()),
                         vk::SubpassContents::eInline);
    pass_ = target.pass();
    extent_ = target.extent_;
    owns_pass_ = true;
    pipeline_ = nullptr;
    set_viewport_scissor(extent_);
  }

  void end_pass() {
    if (!pass_) throw std::logic_error("rhi::CommandList::end_pass without an active pass");
    if (owns_pass_) cmd_.endRenderPass();
    pass_ = {};
    owns_pass_ = false;
    pipeline_ = nullptr;
  }

  void set_viewport(const Viewport &v) {
    cmd_.setViewport(0, vk::Viewport(v.x, v.y, v.width, v.height, v.min_depth, v.max_depth));
  }
  void set_scissor(const Rect2D &r) {
    cmd_.setScissor(0, vk::Rect2D({r.offset.x, r.offset.y}, {r.extent.width, r.extent.height}));
  }
  void set_viewport_scissor(Extent2D e) {
    set_viewport(Viewport::full(e));
    set_scissor(Rect2D{{0, 0}, e});
  }

  void bind_pipeline(Pipeline &pipeline) {
    if (cache_state_ && pipeline_ == &pipeline) return;
    cmd_.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline.variant(pass_));
    pipeline_ = &pipeline;
    bindings_dirty_ = true;
  }

  void push_constants(const void *data, std::uint32_t size, std::uint32_t offset = 0) {
    require_pipeline("push_constants");
    if (offset + size > pipeline_->desc_.push_constant_size)
      throw std::out_of_range("rhi: push constants exceed '" + pipeline_->desc_.debug_name + "' range");
    cmd_.pushConstants(pipeline_->layout_.get(), detail::to_vk(pipeline_->desc_.push_constant_stages), offset, size, data);
  }
  template <typename T> void push_constants(const T &value) {
    push_constants(&value, static_cast<std::uint32_t>(sizeof(T)));
  }

  void bind_uniform(std::uint32_t binding, const Buffer &buffer, std::size_t offset = 0, std::size_t range = 0) {
    stage(binding, Bound{.buffer = buffer.buffer_, .offset = offset, .range = range ? range : buffer.size_ - offset});
  }
  void bind_storage(std::uint32_t binding, const Buffer &buffer, std::size_t offset = 0, std::size_t range = 0) {
    bind_uniform(binding, buffer, offset, range);
  }
  // Copy `size` bytes into this frame's transient ring and bind them as a
  // uniform block. Valid for the current frame only.
  void bind_uniform_data(std::uint32_t binding, const void *data, std::size_t size);
  template <typename T> void bind_uniform_data(std::uint32_t binding, const T &value) {
    bind_uniform_data(binding, &value, sizeof(T));
  }
  // Same, bound as a read-only storage buffer (vertex/fragment pulling).
  void bind_storage_data(std::uint32_t binding, const void *data, std::size_t size) {
    bind_uniform_data(binding, data, size);
  }
  void bind_texture(std::uint32_t binding, TextureRef texture, const Sampler &sampler) {
    if (!texture) throw std::invalid_argument("rhi: bind_texture with an empty TextureRef");
    stage(binding, Bound{.view = texture.view_, .sampler = sampler.sampler_.get()});
  }

  // Copies `size` bytes into the frame's transient ring and binds them as
  // vertex buffer `slot`. Valid until the frame slot is recycled.
  void bind_vertex_data(std::uint32_t slot, const void *data, std::size_t size);

  void bind_vertex_buffer(std::uint32_t slot, const Buffer &buffer, std::size_t offset = 0) {
    const vk::DeviceSize off = offset;
    cmd_.bindVertexBuffers(slot, 1, &buffer.buffer_, &off);
  }
  void bind_index_buffer(const Buffer &buffer, IndexType type, std::size_t offset = 0) {
    cmd_.bindIndexBuffer(buffer.buffer_, offset, type == IndexType::UInt16 ? vk::IndexType::eUint16 : vk::IndexType::eUint32);
  }

  void draw(std::uint32_t vertices, std::uint32_t instances = 1, std::uint32_t first_vertex = 0, std::uint32_t first_instance = 0) {
    flush("draw");
    cmd_.draw(vertices, instances, first_vertex, first_instance);
  }
  void draw_indexed(std::uint32_t indices, std::uint32_t instances = 1, std::uint32_t first_index = 0,
                    std::int32_t vertex_offset = 0, std::uint32_t first_instance = 0) {
    flush("draw_indexed");
    cmd_.drawIndexed(indices, instances, first_index, vertex_offset, first_instance);
  }

  // Copy staging regions into `texture` (outside a render pass). With
  // `generate_mips`, levels 1.. are filtered down from level 0. The texture
  // is left shader-readable; the staging buffer must outlive the frame.
  void upload(Texture &texture, const Buffer &staging, std::span<const TextureUpload> regions,
              bool generate_mips = false);
  void upload(Texture &texture, const Buffer &staging, std::initializer_list<TextureUpload> regions,
              bool generate_mips = false) {
    upload(texture, staging, std::span<const TextureUpload>(regions.begin(), regions.size()), generate_mips);
  }

  // Uploads straight into a render target's color texture (needs
  // RenderTargetDesc::color_usage TransferDst).
  void upload(RenderTarget &target, const Buffer &staging, std::initializer_list<TextureUpload> regions) {
    upload(target.color_, staging, std::span<const TextureUpload>(regions.begin(), regions.size()));
  }

  // Copies mip 0 / layer 0 into `destination` (tightly packed) and makes it
  // visible to the host once the submission completes. Outside a pass; the
  // texture needs TransferSrc usage.
  // Whole-image or partial-region replacement of an engine texture (loader-created)
  // from staging; marks it loaded. Outside a render pass.
  void upload(auroreengine::texture &texture, const Buffer &staging);
  void upload(auroreengine::texture &texture, const Buffer &staging, std::span<const TextureUpload> regions);
  // Copies a single-sample target's color into a texture of the same size
  // and pixel size (e.g. RGBA8 Unorm into RGBA8 sRGB, bits unchanged).
  void copy(const RenderTarget &source, auroreengine::texture &destination);
  void read_back(const Texture &texture, Buffer &destination);
  void read_back(const RenderTarget &target, Buffer &destination) { read_back(target.color_, destination); }
  // A loaded texture's pixels (RGBA8, rows packed) for tests and captures;
  // the texture must come from resource_loader::make_readable_texture().
  void read_back(const auroreengine::texture &texture, Buffer &destination);

  [[nodiscard]] PassRef pass() const noexcept { return pass_; }
  [[nodiscard]] Extent2D extent() const noexcept { return extent_; }

private:
  struct Bound {
    vk::Buffer buffer{};
    std::size_t offset{};
    std::size_t range{};
    vk::ImageView view{};
    vk::Sampler sampler{};
    bool operator==(const Bound &) const = default;
  };

  CommandList(Device &device, vk::CommandBuffer cmd) : device_(&device), cmd_(cmd) {}

  void require_pipeline(const char *what) const {
    if (!pipeline_) throw std::logic_error(std::string("rhi::CommandList::") + what + " before bind_pipeline");
  }
  void stage(std::uint32_t binding, const Bound &b) {
    if (binding >= kMaxBindings) throw std::out_of_range("rhi: binding index exceeds kMaxBindings");
    if (bound_[binding] == b) return;
    bound_[binding] = b;
    bindings_dirty_ = true;
  }
  void flush(const char *what);

  Device *device_{};
  vk::CommandBuffer cmd_{};
  PassRef pass_{};
  Extent2D extent_{};
  bool owns_pass_{false};
  Pipeline *pipeline_{};
  std::array<Bound, kMaxBindings> bound_{};
  bool bindings_dirty_{true};
  bool ring_dirty_{false};
  // Off for interop-wrapped buffers: foreign code may bind between our calls.
  bool cache_state_{true};
  friend class Device;
  friend struct interop_access;
};

export class Device {
public:
  Device(vk::PhysicalDevice physical, vk::Device device, vma::Allocator allocator,
         vk::PipelineCache cache, std::uint32_t frames_in_flight)
      : physical_(physical), device_(device), allocator_(allocator), cache_(cache) {
    arena_.init(device, frames_in_flight);
    const auto limits = physical.getProperties().limits;
    non_coherent_atom_ = static_cast<std::size_t>(std::max<vk::DeviceSize>(limits.nonCoherentAtomSize, 1));
    ring_.init(allocator, device, frames_in_flight,
               static_cast<std::size_t>(std::max(limits.minUniformBufferOffsetAlignment,
                                                 limits.minStorageBufferOffsetAlignment)));
  }
  Device(const Device &) = delete;
  Device &operator=(const Device &) = delete;

  // The queue submit()/execute() run on, its family, and the lock guarding
  // it against the window's own submissions. Set by the window.
  void set_queue(vk::Queue queue, std::uint32_t family, std::recursive_mutex *lock) {
    queue_ = queue;
    queue_family_ = family;
    queue_lock_ = lock;
    pool_.reset();
  }

  // Work recorded and submitted outside the frame loop.
  class Submission {
  public:
    Submission() = default;
    // Blocks until the GPU has finished the work.
    void wait() {
      if (!fence_) return;
      if (device_.waitForFences(fence_.get(), vk::True, UINT64_MAX) != vk::Result::eSuccess)
        throw std::runtime_error("rhi: waiting for a submission failed");
      fence_.reset();
      command_.reset();
    }
    [[nodiscard]] bool done() const { return !fence_ || device_.getFenceStatus(fence_.get()) == vk::Result::eSuccess; }

  private:
    friend class Device;
    vk::Device device_{};
    vk::UniqueFence fence_{};
    vk::UniqueCommandBuffer command_{};
  };
  // Records record(CommandList&) into a fresh command list and submits it;
  // for tools, tests and loads that are not part of a frame. Call from the
  // thread that owns this device.
  template <typename Record> [[nodiscard]] Submission submit(Record &&record) {
    if (!queue_) throw std::logic_error("rhi::Device::submit before set_queue");
    if (!pool_)
      pool_ = device_.createCommandPoolUnique(
          vk::CommandPoolCreateInfo(vk::CommandPoolCreateFlagBits::eTransient, queue_family_));
    Submission out;
    out.device_ = device_;
    out.command_ = std::move(device_.allocateCommandBuffersUnique(
        vk::CommandBufferAllocateInfo(pool_.get(), vk::CommandBufferLevel::ePrimary, 1))[0]);
    out.command_->begin(vk::CommandBufferBeginInfo(vk::CommandBufferUsageFlagBits::eOneTimeSubmit));
    {
      CommandList list(*this, out.command_.get());
      std::forward<Record>(record)(list);
    }
    out.command_->end();
    out.fence_ = device_.createFenceUnique({});
    const vk::CommandBuffer command = out.command_.get();
    if (queue_lock_) {
      std::scoped_lock guard(*queue_lock_);
      queue_.submit(vk::SubmitInfo({}, {}, command), out.fence_.get());
    } else {
      queue_.submit(vk::SubmitInfo({}, {}, command), out.fence_.get());
    }
    return out;
  }
  // submit() and wait for the GPU to finish.
  template <typename Record> void execute(Record &&record) { submit(std::forward<Record>(record)).wait(); }

  struct MemoryBudget { std::uint64_t usage{}, budget{}; };
  // Device memory in use and available to this process, summed over heaps.
  [[nodiscard]] MemoryBudget memory_budget() const {
    MemoryBudget out;
    for (const auto &heap : allocator_.getHeapBudgets()) {
      out.usage += heap.usage;
      out.budget += heap.budget;
    }
    return out;
  }

  // Called by the window after the frame slot's in-flight fence completes.
  void begin_frame(std::uint32_t slot) {
    arena_.begin_frame(slot);
    ring_.begin_frame(slot);
  }

  [[nodiscard]] Buffer create_buffer(std::size_t size, BufferUsageFlags usage, MemoryHint memory,
                                     const std::string &debug_name = {}) {
    Buffer out;
    out.allocator_ = allocator_;
    out.size_ = size;
    const vk::BufferCreateInfo info({}, size, detail::to_vk(usage), vk::SharingMode::eExclusive);
    vma::AllocationCreateInfo alloc{};
    switch (memory) {
    case MemoryHint::GpuOnly: alloc.usage = vma::MemoryUsage::eGpuOnly; break;
    case MemoryHint::CpuToGpuMapped: alloc.usage = vma::MemoryUsage::eCpuToGpu; break;
    case MemoryHint::GpuToCpu: alloc.usage = vma::MemoryUsage::eGpuToCpu; break;
    }
    std::tie(out.buffer_, out.allocation_) = allocator_.createBuffer(info, alloc);
    if (memory != MemoryHint::GpuOnly) out.mapped_ = allocator_.mapMemory(out.allocation_);
    if (!debug_name.empty()) auroreengine::debugName(device_, out.buffer_, debug_name);
    return out;
  }

  [[nodiscard]] Sampler create_sampler(const SamplerDesc &d) {
    Sampler out;
    out.sampler_ = device_.createSamplerUnique(vk::SamplerCreateInfo(
        {}, detail::to_vk(d.mag_filter), detail::to_vk(d.min_filter), detail::to_vk(d.mipmap_mode),
        detail::to_vk(d.address_u), detail::to_vk(d.address_v), detail::to_vk(d.address_w), 0.0F,
        d.max_anisotropy > 0.0F, d.max_anisotropy, false, vk::CompareOp::eNever, d.min_lod, d.max_lod,
        vk::BorderColor::eFloatTransparentBlack, false));
    return out;
  }

  [[nodiscard]] Texture create_texture(TextureDesc d) {
    Texture out;
    out.allocator_ = allocator_;
    const std::uint32_t layers = d.cube ? 6u : 1u;
    if (d.mip_levels == 0) d.mip_levels = full_mip_count(d.extent);
    // Mip generation blits from the previous level.
    if (d.mip_levels > 1) d.usage |= TextureUsage::TransferSrc;
    const bool reinterpreted = d.view_format != PixelFormat::Undefined && d.view_format != d.format;
    auto flags = d.cube ? vk::ImageCreateFlags(vk::ImageCreateFlagBits::eCubeCompatible) : vk::ImageCreateFlags{};
    if (reinterpreted) flags |= vk::ImageCreateFlagBits::eMutableFormat;
    vk::ImageCreateInfo info(flags,
                             vk::ImageType::e2D, detail::to_vk(d.format), vk::Extent3D(d.extent.width, d.extent.height, 1),
                             d.mip_levels, layers, detail::to_vk(d.samples), vk::ImageTiling::eOptimal,
                             detail::to_vk(d.usage), vk::SharingMode::eExclusive);
    vma::AllocationCreateInfo alloc({}, vma::MemoryUsage::eGpuOnly);
    if (d.usage.has(TextureUsage::TransientMsaa)) {
      alloc.preferredFlags = vk::MemoryPropertyFlagBits::eLazilyAllocated;
    }
    std::tie(out.image_, out.allocation_) = allocator_.createImage(info, alloc);
    out.view_ = device_.createImageViewUnique(vk::ImageViewCreateInfo(
        {}, out.image_, d.cube ? vk::ImageViewType::eCube : vk::ImageViewType::e2D,
        detail::to_vk(reinterpreted ? d.view_format : d.format),
        detail::to_vk(d.swizzle), vk::ImageSubresourceRange(detail::aspects_of(d.format), 0, d.mip_levels, 0, layers)));
    if (!d.debug_name.empty()) {
      auroreengine::debugName(device_, out.image_, d.debug_name + " Image");
      auroreengine::debugName(device_, out.view_.get(), d.debug_name + " View");
    }
    out.desc_ = std::move(d);
    return out;
  }

  // `reuse`: a target being replaced (a resize, say). When its layout matches
  // the new one its passes carry over, so pipeline variants stay valid.
  [[nodiscard]] RenderTarget create_render_target(RenderTargetDesc d, RenderTarget *reuse = nullptr) {
    RenderTarget rt;
    const bool msaa = d.samples != SampleCount::e1;
    const bool depth = d.depth_format != PixelFormat::Undefined;
    rt.color_ = create_texture({.extent = d.extent, .format = d.color_format,
                                .usage = d.color_usage | TextureUsage::Sampled | TextureUsage::ColorAttachment,
                                .view_format = d.sampled_format,
                                .debug_name = d.debug_name + " Color"});
    if (d.sampled_format != PixelFormat::Undefined && d.sampled_format != d.color_format) {
      rt.attachment_view_ = device_.createImageViewUnique(vk::ImageViewCreateInfo(
          {}, rt.color_.image_, vk::ImageViewType::e2D, detail::to_vk(d.color_format), {},
          vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)));
    }
    if (msaa) {
      rt.msaa_ = create_texture({.extent = d.extent, .format = d.color_format,
                                 .usage = TextureUsageFlags(TextureUsage::ColorAttachment) | TextureUsage::TransientMsaa,
                                 .samples = d.samples, .view_format = d.sampled_format,
                                 .debug_name = d.debug_name + " MSAA"});
      if (d.sampled_format != PixelFormat::Undefined && d.sampled_format != d.color_format) {
        // msaa_.view_ is in sampled_format; attach through the storage format
        // and keep the sampled-format view for a sharing present pass.
        rt.msaa_alias_view_ = std::move(rt.msaa_.view_);
        rt.msaa_.view_ = device_.createImageViewUnique(vk::ImageViewCreateInfo(
            {}, rt.msaa_.image_, vk::ImageViewType::e2D, detail::to_vk(d.color_format), {},
            vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)));
      }
    }

    // Color is always sampled afterwards: it enters and leaves the pass in
    // SHADER_READ_ONLY_OPTIMAL (UNDEFINED when the previous contents are
    // discarded), which keeps the resource-state invariant.
    const auto color_fmt = detail::to_vk(d.color_format);
    const auto ro = vk::ImageLayout::eShaderReadOnlyOptimal;
    const auto color_initial = d.color_load == LoadOp::Load ? ro : vk::ImageLayout::eUndefined;
    std::vector<vk::AttachmentDescription> attachments;
    attachments.emplace_back(vk::AttachmentDescriptionFlags{}, color_fmt, vk::SampleCountFlagBits::e1,
                             msaa ? vk::AttachmentLoadOp::eDontCare : detail::to_vk(d.color_load),
                             vk::AttachmentStoreOp::eStore, vk::AttachmentLoadOp::eDontCare,
                             vk::AttachmentStoreOp::eDontCare, msaa ? vk::ImageLayout::eUndefined : color_initial, ro);
    const vk::AttachmentReference single_ref(0, vk::ImageLayout::eColorAttachmentOptimal);
    const vk::AttachmentReference msaa_ref(1, vk::ImageLayout::eColorAttachmentOptimal);
    const vk::AttachmentReference depth_ref(msaa ? 2u : 1u, vk::ImageLayout::eDepthStencilAttachmentOptimal);
    if (msaa) {
      attachments.emplace_back(vk::AttachmentDescriptionFlags{}, color_fmt, detail::to_vk(d.samples),
                               d.color_load == LoadOp::Clear ? vk::AttachmentLoadOp::eClear : vk::AttachmentLoadOp::eDontCare,
                               vk::AttachmentStoreOp::eDontCare, vk::AttachmentLoadOp::eDontCare,
                               vk::AttachmentStoreOp::eDontCare, vk::ImageLayout::eUndefined,
                               vk::ImageLayout::eColorAttachmentOptimal);
    }
    if (depth) {
      attachments.emplace_back(vk::AttachmentDescriptionFlags{}, detail::to_vk(d.depth_format), detail::to_vk(d.samples),
                               d.depth_load == LoadOp::Clear ? vk::AttachmentLoadOp::eClear : vk::AttachmentLoadOp::eDontCare,
                               vk::AttachmentStoreOp::eDontCare, vk::AttachmentLoadOp::eDontCare,
                               vk::AttachmentStoreOp::eDontCare, vk::ImageLayout::eUndefined,
                               vk::ImageLayout::eDepthStencilAttachmentOptimal);
    }
    const auto attach_stages = vk::PipelineStageFlagBits::eColorAttachmentOutput |
                               vk::PipelineStageFlagBits::eEarlyFragmentTests |
                               vk::PipelineStageFlagBits::eLateFragmentTests;
    const auto attach_access = vk::AccessFlagBits::eColorAttachmentRead | vk::AccessFlagBits::eColorAttachmentWrite |
                               vk::AccessFlagBits::eDepthStencilAttachmentRead |
                               vk::AccessFlagBits::eDepthStencilAttachmentWrite;
    const std::array dependencies{
        // Earlier sampling and transfer reads of the color image finish first.
        vk::SubpassDependency(vk::SubpassExternal, 0,
                              vk::PipelineStageFlagBits::eFragmentShader | vk::PipelineStageFlagBits::eTransfer | attach_stages,
                              attach_stages,
                              vk::AccessFlagBits::eShaderRead | vk::AccessFlagBits::eColorAttachmentWrite, attach_access),
        vk::SubpassDependency(0, vk::SubpassExternal, attach_stages,
                              vk::PipelineStageFlagBits::eFragmentShader | vk::PipelineStageFlagBits::eVertexShader |
                                  vk::PipelineStageFlagBits::eTransfer,
                              vk::AccessFlagBits::eColorAttachmentWrite,
                              vk::AccessFlagBits::eShaderRead | vk::AccessFlagBits::eTransferRead),
    };
    const auto make_pass = [&](bool with_depth) {
      vk::SubpassDescription subpass({}, vk::PipelineBindPoint::eGraphics, {}, msaa ? msaa_ref : single_ref, {},
                                     with_depth ? &depth_ref : nullptr);
      if (msaa) subpass.pResolveAttachments = &single_ref;
      const auto count = static_cast<std::uint32_t>(attachments.size()) - (depth && !with_depth ? 1u : 0u);
      return device_.createRenderPassUnique(
          vk::RenderPassCreateInfo({}, count, attachments.data(), 1, &subpass,
                                   static_cast<std::uint32_t>(dependencies.size()), dependencies.data()));
    };
    const bool compatible = reuse && reuse->pass_ && reuse->desc_.color_format == d.color_format &&
                            reuse->desc_.depth_format == d.depth_format && reuse->desc_.samples == d.samples &&
                            reuse->desc_.color_load == d.color_load && reuse->desc_.depth_load == d.depth_load;
    if (compatible) {
      rt.pass_ = std::move(reuse->pass_);
      rt.pass_id_ = reuse->pass_id_;
      rt.depth_pass_ = std::move(reuse->depth_pass_);
      rt.depth_pass_id_ = reuse->depth_pass_id_;
      reuse->framebuffer_.reset();
      reuse->depth_framebuffer_.reset();
    } else {
      rt.pass_ = make_pass(false);
      rt.pass_id_ = PassRef::next_id();
      if (depth) {
        rt.depth_pass_ = make_pass(true);
        rt.depth_pass_id_ = PassRef::next_id();
      }
    }

    std::vector<vk::ImageView> views{rt.attachment_view_ ? rt.attachment_view_.get() : rt.color_.view_.get()};
    if (msaa) views.push_back(rt.msaa_.view_.get());
    rt.framebuffer_ = device_.createFramebufferUnique(
        vk::FramebufferCreateInfo({}, rt.pass_.get(), views, d.extent.width, d.extent.height, 1));
    if (!d.debug_name.empty()) auroreengine::debugName(device_, rt.pass_.get(), d.debug_name + " Pass");
    rt.desc_ = std::move(d);
    if (depth && !rt.desc_.depth_on_demand) ensure_depth(rt);
    return rt;
  }

  // Allocates the depth image and framebuffer of a depth_on_demand target.
  void ensure_depth(RenderTarget &rt) {
    const auto &d = rt.desc_;
    if (d.depth_format == PixelFormat::Undefined) throw std::logic_error("rhi: render target has no depth format");
    if (rt.depth_framebuffer_) return;
    rt.depth_ = create_texture({.extent = d.extent, .format = d.depth_format,
                                .usage = TextureUsageFlags(TextureUsage::DepthAttachment) | TextureUsage::TransientMsaa,
                                .samples = d.samples, .debug_name = d.debug_name + " Depth"});
    std::vector<vk::ImageView> views{rt.attachment_view_ ? rt.attachment_view_.get() : rt.color_.view_.get()};
    if (d.samples != SampleCount::e1) views.push_back(rt.msaa_.view_.get());
    views.push_back(rt.depth_.view_.get());
    rt.depth_framebuffer_ = device_.createFramebufferUnique(
        vk::FramebufferCreateInfo({}, rt.depth_pass_.get(), views, d.extent.width, d.extent.height, 1));
  }


  [[nodiscard]] Pipeline create_pipeline(PipelineDesc d) {
    Pipeline p;
    p.device_ = device_;
    p.cache_ = cache_;
    p.vertex_ = auroreengine::createShader(device_, d.vertex.spirv);
    p.fragment_ = auroreengine::createShader(device_, d.fragment.spirv);
    std::vector<vk::DescriptorSetLayoutBinding> layout_bindings;
    for (const auto &b : d.bindings) {
      if (b.binding >= CommandList::kMaxBindings) throw std::out_of_range("rhi: binding index exceeds kMaxBindings");
      layout_bindings.emplace_back(b.binding, detail::to_vk(b.type), 1, detail::to_vk(b.stages));
      p.max_binding_ = std::max(p.max_binding_, b.binding + 1);
    }
    if (!layout_bindings.empty())
      p.set_layout_ = device_.createDescriptorSetLayoutUnique(vk::DescriptorSetLayoutCreateInfo({}, layout_bindings));
    std::vector<vk::PushConstantRange> ranges;
    if (d.push_constant_size)
      ranges.emplace_back(detail::to_vk(d.push_constant_stages), 0, d.push_constant_size);
    const vk::DescriptorSetLayout set_layout = p.set_layout_.get();
    p.layout_ = device_.createPipelineLayoutUnique(
        vk::PipelineLayoutCreateInfo({}, set_layout ? 1u : 0u, set_layout ? &set_layout : nullptr,
                                     static_cast<std::uint32_t>(ranges.size()), ranges.data()));
    p.desc_ = std::move(d);
    // The blobs reference embedded storage only during module creation.
    p.desc_.vertex.spirv = {};
    p.desc_.fragment.spirv = {};
    return p;
  }

  [[nodiscard]] vk::Device native_device() const noexcept { return device_; }
  [[nodiscard]] std::size_t non_coherent_atom_size() const noexcept { return non_coherent_atom_; }

private:
  vk::DescriptorSet allocate_set(vk::DescriptorSetLayout layout) { return arena_.allocate(layout); }

  vk::PhysicalDevice physical_{};
  vk::Device device_{};
  vma::Allocator allocator_{};
  std::size_t non_coherent_atom_{64};
  vk::Queue queue_{};
  std::uint32_t queue_family_{};
  std::recursive_mutex *queue_lock_{};
  vk::UniqueCommandPool pool_{};
  vk::PipelineCache cache_{};
  DescriptorArena arena_{};
  TransientRing ring_{};
  friend class CommandList;
  friend struct interop_access;
};

void CommandList::upload(auroreengine::texture &tex, const Buffer &staging) {
  const TextureUpload whole{.extent = {static_cast<std::uint32_t>(tex.width), static_cast<std::uint32_t>(tex.height)}};
  upload(tex, staging, std::span<const TextureUpload>(&whole, 1));
}

void CommandList::upload(auroreengine::texture &tex, const Buffer &staging, std::span<const TextureUpload> regions) {
  if (pass_) throw std::logic_error("rhi::CommandList::upload inside a render pass");
  if (regions.empty()) return;
  const bool sampled = tex.loaded.load(std::memory_order_acquire);
  const vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
  cmd_.pipelineBarrier(sampled ? vk::PipelineStageFlagBits::eFragmentShader : vk::PipelineStageFlagBits::eTopOfPipe,
                       vk::PipelineStageFlagBits::eTransfer, {}, nullptr, nullptr,
                       vk::ImageMemoryBarrier(sampled ? vk::AccessFlags(vk::AccessFlagBits::eShaderRead) : vk::AccessFlags{},
                                              vk::AccessFlagBits::eTransferWrite,
                                              sampled ? vk::ImageLayout::eShaderReadOnlyOptimal : vk::ImageLayout::eUndefined,
                                              vk::ImageLayout::eTransferDstOptimal, vk::QueueFamilyIgnored,
                                              vk::QueueFamilyIgnored, tex.image, range));
  std::vector<vk::BufferImageCopy> copies;
  copies.reserve(regions.size());
  for (const auto &r : regions) {
    const std::uint32_t w = r.extent.width ? r.extent.width : static_cast<std::uint32_t>(tex.width);
    const std::uint32_t h = r.extent.height ? r.extent.height : static_cast<std::uint32_t>(tex.height);
    copies.emplace_back(r.buffer_offset, r.row_pixels, 0,
                        vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, r.mip, r.layer, 1),
                        vk::Offset3D(r.offset.x, r.offset.y, 0), vk::Extent3D(w, h, 1));
  }
  cmd_.copyBufferToImage(staging.buffer_, tex.image, vk::ImageLayout::eTransferDstOptimal, copies);
  cmd_.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, nullptr,
                       nullptr,
                       vk::ImageMemoryBarrier(vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                                              vk::ImageLayout::eTransferDstOptimal,
                                              vk::ImageLayout::eShaderReadOnlyOptimal, vk::QueueFamilyIgnored,
                                              vk::QueueFamilyIgnored, tex.image, range));
  tex.loaded.store(true, std::memory_order_release);
}

void CommandList::copy(const RenderTarget &source, auroreengine::texture &tex) {
  if (pass_) throw std::logic_error("rhi::CommandList::copy inside a render pass");
  const auto &from = source.color_;
  if (!from || from.desc_.samples != SampleCount::e1 || static_cast<int>(from.desc_.extent.width) != tex.width ||
      static_cast<int>(from.desc_.extent.height) != tex.height)
    throw std::invalid_argument("rhi::CommandList::copy needs a single-sample source the texture's size");
  const vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
  const bool sampled = tex.loaded.load(std::memory_order_acquire);
  const auto read = vk::ImageLayout::eShaderReadOnlyOptimal;
  const std::array before{
      // The source was last written by a pass or a transfer.
      vk::ImageMemoryBarrier(vk::AccessFlagBits::eMemoryWrite, vk::AccessFlagBits::eTransferRead, read,
                             vk::ImageLayout::eTransferSrcOptimal, vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                             from.image_, range),
      vk::ImageMemoryBarrier(sampled ? vk::AccessFlags(vk::AccessFlagBits::eShaderRead) : vk::AccessFlags{},
                             vk::AccessFlagBits::eTransferWrite, sampled ? read : vk::ImageLayout::eUndefined,
                             vk::ImageLayout::eTransferDstOptimal, vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                             tex.image, range),
  };
  cmd_.pipelineBarrier(vk::PipelineStageFlagBits::eAllCommands, vk::PipelineStageFlagBits::eTransfer, {}, nullptr,
                       nullptr, before);
  const vk::ImageSubresourceLayers layers(vk::ImageAspectFlagBits::eColor, 0, 0, 1);
  cmd_.copyImage(from.image_, vk::ImageLayout::eTransferSrcOptimal, tex.image, vk::ImageLayout::eTransferDstOptimal,
                 vk::ImageCopy(layers, {}, layers, {}, vk::Extent3D(from.desc_.extent.width, from.desc_.extent.height, 1)));
  const std::array after{
      vk::ImageMemoryBarrier(vk::AccessFlagBits::eTransferRead, vk::AccessFlagBits::eShaderRead,
                             vk::ImageLayout::eTransferSrcOptimal, read, vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                             from.image_, range),
      vk::ImageMemoryBarrier(vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                             vk::ImageLayout::eTransferDstOptimal, read, vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                             tex.image, range),
  };
  cmd_.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, nullptr,
                       nullptr, after);
  tex.loaded.store(true, std::memory_order_release);
}

void CommandList::read_back(const auroreengine::texture &tex, Buffer &destination) {
  if (pass_) throw std::logic_error("rhi::CommandList::read_back inside a render pass");
  if (!tex.loaded.load(std::memory_order_acquire)) throw std::logic_error("rhi::CommandList::read_back of an unloaded texture");
  const vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
  const auto read = vk::ImageLayout::eShaderReadOnlyOptimal, src = vk::ImageLayout::eTransferSrcOptimal;
  cmd_.pipelineBarrier(vk::PipelineStageFlagBits::eAllCommands, vk::PipelineStageFlagBits::eTransfer, {}, nullptr, nullptr,
                       vk::ImageMemoryBarrier(vk::AccessFlagBits::eMemoryWrite, vk::AccessFlagBits::eTransferRead, read, src,
                                              vk::QueueFamilyIgnored, vk::QueueFamilyIgnored, tex.image, range));
  cmd_.copyImageToBuffer(tex.image, src, destination.buffer_,
                         vk::BufferImageCopy(0, 0, 0, vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1), {},
                                             vk::Extent3D(static_cast<std::uint32_t>(tex.width),
                                                          static_cast<std::uint32_t>(tex.height), 1)));
  cmd_.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, nullptr, nullptr,
                       vk::ImageMemoryBarrier(vk::AccessFlagBits::eTransferRead, vk::AccessFlagBits::eShaderRead, src, read,
                                              vk::QueueFamilyIgnored, vk::QueueFamilyIgnored, tex.image, range));
  cmd_.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eHost, {},
                       vk::MemoryBarrier(vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eHostRead), nullptr,
                       nullptr);
}

void CommandList::read_back(const Texture &tex, Buffer &destination) {
  if (pass_) throw std::logic_error("rhi::CommandList::read_back inside a render pass");
  const auto read = vk::ImageLayout::eShaderReadOnlyOptimal;
  const auto src = vk::ImageLayout::eTransferSrcOptimal;
  const vk::ImageSubresourceRange range(detail::aspects_of(tex.desc_.format), 0, 1, 0, 1);
  const auto barrier = [&](vk::ImageLayout from, vk::ImageLayout to, vk::AccessFlags a, vk::AccessFlags b,
                           vk::PipelineStageFlags sa, vk::PipelineStageFlags sb) {
    cmd_.pipelineBarrier(sa, sb, {}, nullptr, nullptr,
                         vk::ImageMemoryBarrier(a, b, from, to, vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                                                tex.image_, range));
  };
  // The last writer may be a pass, a transfer or a blit.
  barrier(read, src, vk::AccessFlagBits::eMemoryWrite, vk::AccessFlagBits::eTransferRead,
          vk::PipelineStageFlagBits::eAllCommands, vk::PipelineStageFlagBits::eTransfer);
  cmd_.copyImageToBuffer(tex.image_, src, destination.buffer_,
                         vk::BufferImageCopy(0, 0, 0, vk::ImageSubresourceLayers(range.aspectMask, 0, 0, 1), {},
                                             vk::Extent3D(tex.desc_.extent.width, tex.desc_.extent.height, 1)));
  barrier(src, read, vk::AccessFlagBits::eTransferRead, vk::AccessFlagBits::eShaderRead,
          vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader);
  cmd_.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eHost, {},
                       vk::MemoryBarrier(vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eHostRead), nullptr,
                       nullptr);
}

void CommandList::upload(Texture &tex, const Buffer &staging, std::span<const TextureUpload> regions,
                         bool generate_mips) {
  if (pass_) throw std::logic_error("rhi::CommandList::upload inside a render pass");
  const auto &d = tex.desc_;
  const std::uint32_t layers = d.cube ? 6u : 1u;
  const auto aspect = detail::aspects_of(d.format);
  const auto all = vk::ImageSubresourceRange(aspect, 0, d.mip_levels, 0, layers);
  const auto mip_range = [&](std::uint32_t mip) { return vk::ImageSubresourceRange(aspect, mip, 1, 0, layers); };
  const auto barrier = [&](vk::ImageLayout from, vk::ImageLayout to, vk::AccessFlags src, vk::AccessFlags dst,
                           vk::PipelineStageFlags src_stage, vk::PipelineStageFlags dst_stage,
                           const vk::ImageSubresourceRange &range) {
    cmd_.pipelineBarrier(src_stage, dst_stage, {}, nullptr, nullptr,
                         vk::ImageMemoryBarrier(src, dst, from, to, vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                                                tex.image_, range));
  };
  const auto read = vk::ImageLayout::eShaderReadOnlyOptimal;
  const auto dst_layout = vk::ImageLayout::eTransferDstOptimal;
  const auto src_layout = vk::ImageLayout::eTransferSrcOptimal;
  const auto xfer = vk::PipelineStageFlagBits::eTransfer;
  const auto frag = vk::PipelineStageFlagBits::eFragmentShader;

  barrier(tex.layout_, dst_layout, tex.layout_ == read ? vk::AccessFlagBits::eShaderRead : vk::AccessFlags{},
          vk::AccessFlagBits::eTransferWrite,
          tex.layout_ == read ? frag : vk::PipelineStageFlagBits::eTopOfPipe, xfer, all);

  std::vector<vk::BufferImageCopy> copies;
  copies.reserve(regions.size());
  for (const auto &r : regions) {
    const std::uint32_t w = r.extent.width ? r.extent.width : std::max(1u, d.extent.width >> r.mip);
    const std::uint32_t h = r.extent.height ? r.extent.height : std::max(1u, d.extent.height >> r.mip);
    copies.emplace_back(r.buffer_offset, r.row_pixels, 0, vk::ImageSubresourceLayers(aspect, r.mip, r.layer, 1),
                        vk::Offset3D(r.offset.x, r.offset.y, 0), vk::Extent3D(w, h, 1));
  }
  cmd_.copyBufferToImage(staging.buffer_, tex.image_, dst_layout, copies);

  if (generate_mips && d.mip_levels > 1) {
    auto mip_w = static_cast<std::int32_t>(d.extent.width);
    auto mip_h = static_cast<std::int32_t>(d.extent.height);
    for (std::uint32_t mip = 1; mip < d.mip_levels; ++mip) {
      barrier(dst_layout, src_layout, vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eTransferRead, xfer,
              xfer, mip_range(mip - 1));
      const std::int32_t next_w = std::max(1, mip_w / 2);
      const std::int32_t next_h = std::max(1, mip_h / 2);
      const vk::ImageBlit blit(vk::ImageSubresourceLayers(aspect, mip - 1, 0, layers),
                               {vk::Offset3D{0, 0, 0}, vk::Offset3D{mip_w, mip_h, 1}},
                               vk::ImageSubresourceLayers(aspect, mip, 0, layers),
                               {vk::Offset3D{0, 0, 0}, vk::Offset3D{next_w, next_h, 1}});
      cmd_.blitImage(tex.image_, src_layout, tex.image_, dst_layout, blit, vk::Filter::eLinear);
      barrier(src_layout, read, vk::AccessFlagBits::eTransferRead, vk::AccessFlagBits::eShaderRead, xfer, frag,
              mip_range(mip - 1));
      mip_w = next_w;
      mip_h = next_h;
    }
    barrier(dst_layout, read, vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead, xfer, frag,
            mip_range(d.mip_levels - 1));
  } else {
    barrier(dst_layout, read, vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead, xfer, frag, all);
  }
  tex.layout_ = read;
}

void CommandList::bind_vertex_data(std::uint32_t slot, const void *data, std::size_t size) {
  auto slice = device_->ring_.allocate(size);
  std::memcpy(slice.ptr, data, size);
  const vk::DeviceSize offset = slice.offset;
  cmd_.bindVertexBuffers(slot, 1, &slice.buffer, &offset);
  ring_dirty_ = true;
}

void CommandList::bind_uniform_data(std::uint32_t binding, const void *data, std::size_t size) {
  auto slice = device_->ring_.allocate(size);
  std::memcpy(slice.ptr, data, size);
  stage(binding, Bound{.buffer = slice.buffer, .offset = slice.offset, .range = size});
  ring_dirty_ = true;
}

void CommandList::flush(const char *what) {
  require_pipeline(what);
  if (ring_dirty_) {
    device_->ring_.flush();
    ring_dirty_ = false;
  }
  if (!bindings_dirty_ || !pipeline_->set_layout_) return;
  const auto set = device_->allocate_set(pipeline_->set_layout_.get());
  std::array<vk::DescriptorBufferInfo, kMaxBindings> buffers{};
  std::array<vk::DescriptorImageInfo, kMaxBindings> images{};
  std::array<vk::WriteDescriptorSet, kMaxBindings> writes{};
  std::uint32_t count = 0;
  for (const auto &b : pipeline_->desc_.bindings) {
    const auto &bound = bound_[b.binding];
    auto &w = writes[count++];
    w = vk::WriteDescriptorSet(set, b.binding, 0, 1, detail::to_vk(b.type));
    if (b.type == BindingType::Texture) {
      if (!bound.view)
        throw std::logic_error("rhi: '" + pipeline_->desc_.debug_name + "' binding " + std::to_string(b.binding) + " has no texture");
      images[b.binding] = vk::DescriptorImageInfo(bound.sampler, bound.view, vk::ImageLayout::eShaderReadOnlyOptimal);
      w.pImageInfo = &images[b.binding];
    } else {
      if (!bound.buffer)
        throw std::logic_error("rhi: '" + pipeline_->desc_.debug_name + "' binding " + std::to_string(b.binding) + " has no buffer");
      buffers[b.binding] = vk::DescriptorBufferInfo(bound.buffer, bound.offset, bound.range);
      w.pBufferInfo = &buffers[b.binding];
    }
  }
  device_->device_.updateDescriptorSets(count, writes.data(), 0, nullptr);
  cmd_.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, pipeline_->layout_.get(), 0, set, {});
  bindings_dirty_ = false;
}

// Vulkan interop for engine internals and for clients mid-migration. Every
// use outside AuroreEngine is migration debt: the GLES32 backend omits it.
struct interop_access {
  static PassRef pass(vk::RenderPass p, SampleCount s, bool depth) { return PassRef(p, s, depth); }
  static CommandList commands(Device &d, vk::CommandBuffer cb, PassRef active, Extent2D extent) {
    CommandList c(d, cb);
    c.pass_ = active;
    c.extent_ = extent;
    c.owns_pass_ = false;
    c.cache_state_ = false;
    return c;
  }
  static TextureRef texture(vk::ImageView view, PixelFormat f, Extent2D e) { return TextureRef(view, f, e); }
  static vk::ImageView view(TextureRef t) { return t.view_; }
  static vk::RenderPass pass(PassRef p) { return p.pass_; }
  static vk::CommandBuffer command_buffer(const CommandList &c) { return c.cmd_; }
  static vk::Buffer buffer(const Buffer &b) { return b.buffer_; }
  static vk::Sampler sampler(const Sampler &s) { return s.sampler_.get(); }
  static vk::Device device(const Device &d) { return d.device_; }
  static PresentTarget present_target(Device &device, std::span<const vk::ImageView> views, vk::Format format,
                                      vk::Extent2D extent, vk::ImageLayout final_layout, PresentTargetDesc desc,
                                      PresentTarget *reuse) {
    PresentTarget out;
    out.format_ = format;
    out.final_layout_ = final_layout;
    const auto dev = device.device_;
    const bool msaa = desc.samples != SampleCount::e1;
    out.extent_ = Extent2D{extent.width, extent.height};
    vk::ImageView msaa_view{};
    if (msaa) {
      if (desc.share_msaa) {
        const auto &shared = *desc.share_msaa;
        const auto shared_format = shared.msaa_alias_view_ ? shared.desc_.sampled_format : shared.desc_.color_format;
        if (shared.desc_.samples != desc.samples || shared.desc_.extent.width != extent.width ||
            shared.desc_.extent.height != extent.height || detail::to_vk(shared_format) != format)
          throw std::logic_error("rhi: present target cannot share an incompatible MSAA image");
        msaa_view = shared.msaa_alias_view_ ? shared.msaa_alias_view_.get() : shared.msaa_.view_.get();
      } else {
        out.msaa_ = device.create_texture({.extent = out.extent_, .format = detail::from_vk(format),
                                           .usage = TextureUsageFlags(TextureUsage::ColorAttachment) | TextureUsage::TransientMsaa,
                                           .samples = desc.samples, .debug_name = desc.debug_name + " MSAA"});
        msaa_view = out.msaa_.view_.get();
      }
    }
    std::vector<vk::AttachmentDescription> attachments;
    if (msaa) {
      attachments.emplace_back(vk::AttachmentDescriptionFlags{}, format, detail::to_vk(desc.samples),
                               vk::AttachmentLoadOp::eClear, vk::AttachmentStoreOp::eDontCare,
                               vk::AttachmentLoadOp::eDontCare, vk::AttachmentStoreOp::eDontCare,
                               vk::ImageLayout::eUndefined, vk::ImageLayout::eColorAttachmentOptimal);
    }
    attachments.emplace_back(vk::AttachmentDescriptionFlags{}, format, vk::SampleCountFlagBits::e1,
                             msaa ? vk::AttachmentLoadOp::eDontCare : vk::AttachmentLoadOp::eClear,
                             vk::AttachmentStoreOp::eStore, vk::AttachmentLoadOp::eDontCare,
                             vk::AttachmentStoreOp::eDontCare, vk::ImageLayout::eUndefined, final_layout);
    const vk::AttachmentReference color_ref(0, vk::ImageLayout::eColorAttachmentOptimal);
    const vk::AttachmentReference resolve_ref(1, vk::ImageLayout::eColorAttachmentOptimal);
    vk::SubpassDescription subpass({}, vk::PipelineBindPoint::eGraphics, {}, color_ref);
    if (msaa) subpass.pResolveAttachments = &resolve_ref;
    const vk::SubpassDependency dependency(
        vk::SubpassExternal, 0,
        vk::PipelineStageFlagBits::eTransfer | vk::PipelineStageFlagBits::eFragmentShader |
            vk::PipelineStageFlagBits::eColorAttachmentOutput,
        vk::PipelineStageFlagBits::eColorAttachmentOutput,
        vk::AccessFlagBits::eTransferWrite | vk::AccessFlagBits::eColorAttachmentWrite,
        vk::AccessFlagBits::eColorAttachmentWrite);
    if (reuse && reuse->pass_ && reuse->format_ == format && reuse->final_layout_ == final_layout &&
        reuse->desc_.samples == desc.samples) {
      reuse->framebuffers_.clear();
      out.pass_ = std::move(reuse->pass_);
      out.pass_id_ = reuse->pass_id_;
    } else {
      out.pass_ = dev.createRenderPassUnique(vk::RenderPassCreateInfo({}, attachments, subpass, dependency));
      out.pass_id_ = PassRef::next_id();
    }
    for (const auto view : views) {
      const std::array<vk::ImageView, 2> fb_views{msaa ? msaa_view : view, view};
      out.framebuffers_.push_back(dev.createFramebufferUnique(
          vk::FramebufferCreateInfo({}, out.pass_.get(), msaa ? 2u : 1u, fb_views.data(), extent.width, extent.height, 1)));
    }
    if (!desc.debug_name.empty()) auroreengine::debugName(dev, out.pass_.get(), desc.debug_name + " Pass");
    out.desc_ = std::move(desc);
    return out;
  }
  static vma::Allocator allocator(const Device &d) { return d.allocator_; }
};

// Adopt an engine-loaded texture (resource_loader) as a sampled RHI view.
export TextureRef texture_ref(const auroreengine::texture &t) {
  return interop_access::texture(t.imageView.get(), detail::from_vk(t.format()),
                                 Extent2D{static_cast<std::uint32_t>(t.width), static_cast<std::uint32_t>(t.height)});
}

export namespace interop {
// Engine-internal: builds a PresentTarget over the window's presentation images.
inline PresentTarget create_present_target(Device &device, std::span<const vk::ImageView> views, vk::Format format,
                                           vk::Extent2D extent, vk::ImageLayout final_layout, PresentTargetDesc desc,
                                           PresentTarget *reuse = nullptr) {
  return interop_access::present_target(device, views, format, extent, final_layout, std::move(desc), reuse);
}
inline PassRef wrap_pass(vk::RenderPass pass, vk::SampleCountFlagBits samples, bool depth = false) {
  return interop_access::pass(pass, detail::from_vk(samples), depth);
}
// Record into a command buffer whose render pass was begun by the caller.
inline CommandList wrap_commands(Device &device, vk::CommandBuffer cb, PassRef active_pass, vk::Extent2D extent) {
  return interop_access::commands(device, cb, active_pass, Extent2D{extent.width, extent.height});
}
inline CommandList wrap_commands(Device &device, vk::CommandBuffer cb) {
  return interop_access::commands(device, cb, {}, {});
}
inline TextureRef wrap_texture(vk::ImageView view, vk::Format format, vk::Extent2D extent) {
  return interop_access::texture(view, detail::from_vk(format), Extent2D{extent.width, extent.height});
}
inline TextureRef wrap_texture(vk::ImageView view) {
  return interop_access::texture(view, PixelFormat::Undefined, Extent2D{});
}
inline vk::ImageView native(TextureRef t) { return interop_access::view(t); }
inline vk::RenderPass native(PassRef p) { return interop_access::pass(p); }
inline vk::CommandBuffer native(const CommandList &c) { return interop_access::command_buffer(c); }
inline vk::Buffer native(const Buffer &b) { return interop_access::buffer(b); }
inline vk::Sampler native(const Sampler &s) { return interop_access::sampler(s); }
inline vk::Device native_device(const Device &d) { return interop_access::device(d); }
inline vma::Allocator native_allocator(const Device &d) { return interop_access::allocator(d); }
inline vk::Format to_vk(PixelFormat f) { return detail::to_vk(f); }
inline vk::SampleCountFlagBits to_vk(SampleCount s) { return detail::to_vk(s); }
inline vk::PresentModeKHR to_vk(PresentMode m) { return detail::to_vk(m); }
inline SampleCount from_vk(vk::SampleCountFlagBits s) { return detail::from_vk(s); }
inline PixelFormat from_vk(vk::Format f) { return detail::from_vk(f); }
} // namespace interop

#else // AUROREENGINE_BACKEND_GLES32

export constexpr std::size_t kTransientChunkSize = 256 * 1024;
inline constexpr std::uint32_t kPushConstantBinding = 16;
inline constexpr std::size_t kPushConstantCapacity = 1024;

namespace detail {

struct GlFormat {
  gles::GLenum internal{};
  gles::GLenum format{};
  gles::GLenum type{};
};

constexpr GlFormat to_gl(PixelFormat f) {
  switch (f) {
  case PixelFormat::RGBA8Unorm:
  case PixelFormat::BGRA8Unorm: return {gles::kRgba8, gles::kRgba, gles::kUnsignedByte};
  case PixelFormat::RGBA8Srgb:
  case PixelFormat::BGRA8Srgb: return {gles::kSrgb8Alpha8, gles::kRgba, gles::kUnsignedByte};
  case PixelFormat::R8Unorm: return {gles::kR8, gles::kRed, gles::kUnsignedByte};
  case PixelFormat::RG8Unorm: return {gles::kRg8, gles::kRg, gles::kUnsignedByte};
  case PixelFormat::R16F: return {gles::kR16f, gles::kRed, gles::kHalfFloat};
  case PixelFormat::RG16F: return {gles::kRg16f, gles::kRg, gles::kHalfFloat};
  case PixelFormat::RGBA16F: return {gles::kRgba16f, gles::kRgba, gles::kHalfFloat};
  case PixelFormat::R32F: return {gles::kR32f, gles::kRed, gles::kFloat};
  case PixelFormat::RGBA32F: return {gles::kRgba32f, gles::kRgba, gles::kFloat};
  case PixelFormat::D32F: return {gles::kDepthComponent32f, gles::kDepthComponent, gles::kFloat};
  case PixelFormat::D24S8: return {gles::kDepth24Stencil8, gles::kDepthStencil, gles::kUnsignedInt};
  case PixelFormat::Undefined: break;
  }
  return {gles::kRgba8, gles::kRgba, gles::kUnsignedByte};
}

constexpr gles::GLenum to_gl(BlendFactor f) {
  switch (f) {
  case BlendFactor::Zero: return gles::kZero;
  case BlendFactor::One: return gles::kOne;
  case BlendFactor::SrcColor: return gles::kSrcColor;
  case BlendFactor::OneMinusSrcColor: return gles::kOneMinusSrcColor;
  case BlendFactor::DstColor: return gles::kDstColor;
  case BlendFactor::OneMinusDstColor: return gles::kOneMinusDstColor;
  case BlendFactor::SrcAlpha: return gles::kSrcAlpha;
  case BlendFactor::OneMinusSrcAlpha: return gles::kOneMinusSrcAlpha;
  case BlendFactor::DstAlpha: return gles::kDstAlpha;
  case BlendFactor::OneMinusDstAlpha: return gles::kOneMinusDstAlpha;
  case BlendFactor::ConstantColor: return gles::kConstantColor;
  case BlendFactor::OneMinusConstantColor: return gles::kOneMinusConstantColor;
  }
  return gles::kOne;
}

constexpr gles::GLenum to_gl(BlendOp o) {
  switch (o) {
  case BlendOp::Add: return gles::kFuncAdd;
  case BlendOp::Subtract: return gles::kFuncSubtract;
  case BlendOp::ReverseSubtract: return gles::kFuncReverseSubtract;
  case BlendOp::Min: return gles::kMin;
  case BlendOp::Max: return gles::kMax;
  }
  return gles::kFuncAdd;
}

constexpr gles::GLenum to_gl(CompareOp c) {
  switch (c) {
  case CompareOp::Never: return gles::kNever;
  case CompareOp::Less: return gles::kLess;
  case CompareOp::Equal: return gles::kEqual;
  case CompareOp::LessOrEqual: return gles::kLequal;
  case CompareOp::Greater: return gles::kGreater;
  case CompareOp::NotEqual: return gles::kNotequal;
  case CompareOp::GreaterOrEqual: return gles::kGequal;
  case CompareOp::Always: return gles::kAlways;
  }
  return gles::kAlways;
}

constexpr gles::GLenum to_gl(Topology t) {
  switch (t) {
  case Topology::TriangleList: return gles::kTriangles;
  case Topology::TriangleStrip: return gles::kTriangleStrip;
  case Topology::LineList: return gles::kLines;
  case Topology::LineStrip: return gles::kLineStrip;
  case Topology::PointList: return gles::kPoints;
  }
  return gles::kTriangles;
}

constexpr gles::GLenum to_gl(AddressMode a) {
  switch (a) {
  case AddressMode::Repeat: return gles::kRepeat;
  case AddressMode::MirroredRepeat: return gles::kMirroredRepeat;
  case AddressMode::ClampToEdge: return gles::kClampToEdge;
  case AddressMode::ClampToBorder: return gles::kClampToBorder;
  }
  return gles::kClampToEdge;
}

constexpr gles::GLenum to_gl_min_filter(Filter min_f, MipmapMode mip, float max_lod) {
  if (max_lod <= 0.0F) return min_f == Filter::Nearest ? gles::kNearest : gles::kLinear;
  if (min_f == Filter::Nearest)
    return mip == MipmapMode::Nearest ? gles::kNearestMipmapNearest : gles::kNearestMipmapLinear;
  return mip == MipmapMode::Nearest ? gles::kLinearMipmapNearest : gles::kLinearMipmapLinear;
}

struct GlVertexFormat {
  gles::GLint count{};
  gles::GLenum type{};
  bool normalized{false};
  bool integer{false};
};

constexpr GlVertexFormat to_gl(VertexFormat f) {
  switch (f) {
  case VertexFormat::Float: return {1, gles::kFloat, false, false};
  case VertexFormat::Float2: return {2, gles::kFloat, false, false};
  case VertexFormat::Float3: return {3, gles::kFloat, false, false};
  case VertexFormat::Float4: return {4, gles::kFloat, false, false};
  case VertexFormat::UByte4Norm: return {4, gles::kUnsignedByte, true, false};
  case VertexFormat::UShort2Norm: return {2, gles::kUnsignedShort, true, false};
  case VertexFormat::UInt: return {1, gles::kUnsignedInt, false, true};
  case VertexFormat::UInt2: return {2, gles::kUnsignedInt, false, true};
  case VertexFormat::Int: return {1, gles::kInt, false, true};
  case VertexFormat::Int2: return {2, gles::kInt, false, true};
  }
  return {1, gles::kFloat, false, false};
}

inline void apply_swizzle(gles::GLenum target, Swizzle s) {
  auto &g = gles::gl();
  if (s == Swizzle::RRR1) {
    g.TexParameteri(target, gles::kTextureSwizzleR, static_cast<gles::GLint>(gles::kRed));
    g.TexParameteri(target, gles::kTextureSwizzleG, static_cast<gles::GLint>(gles::kRed));
    g.TexParameteri(target, gles::kTextureSwizzleB, static_cast<gles::GLint>(gles::kRed));
    g.TexParameteri(target, gles::kTextureSwizzleA, static_cast<gles::GLint>(gles::kOne));
  } else if (s == Swizzle::RRRR) {
    g.TexParameteri(target, gles::kTextureSwizzleR, static_cast<gles::GLint>(gles::kRed));
    g.TexParameteri(target, gles::kTextureSwizzleG, static_cast<gles::GLint>(gles::kRed));
    g.TexParameteri(target, gles::kTextureSwizzleB, static_cast<gles::GLint>(gles::kRed));
    g.TexParameteri(target, gles::kTextureSwizzleA, static_cast<gles::GLint>(gles::kRed));
  }
}

// SPIRV-Cross emits push-constant blocks as `layout(std140) uniform <BlockName>`
// (without `binding =`), while regular UBOs always carry `binding = N`.
inline void collect_push_blocks(std::string_view glsl, std::vector<std::string> &out) {
  constexpr std::string_view kNeedle = "layout(std140) uniform ";
  std::size_t pos = 0;
  while ((pos = glsl.find(kNeedle, pos)) != std::string_view::npos) {
    pos += kNeedle.size();
    while (pos < glsl.size() && (glsl[pos] == ' ' || glsl[pos] == '\t')) ++pos;
    const std::size_t start = pos;
    while (pos < glsl.size() &&
           ((glsl[pos] >= 'a' && glsl[pos] <= 'z') || (glsl[pos] >= 'A' && glsl[pos] <= 'Z') ||
            (glsl[pos] >= '0' && glsl[pos] <= '9') || glsl[pos] == '_'))
      ++pos;
    if (pos > start) {
      std::string name(glsl.substr(start, pos - start));
      if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
    }
  }
}

inline gles::GLuint compile_shader(gles::GLenum stage, std::string_view source, const std::string &name) {
  auto &g = gles::gl();
  if (source.empty()) throw std::runtime_error("rhi(GLES32): empty ESSL source for '" + name + "'");
  const gles::GLuint shader = g.CreateShader(stage);
  const auto *ptr = source.data();
  const auto len = static_cast<gles::GLint>(source.size());
  g.ShaderSource(shader, 1, &ptr, &len);
  g.CompileShader(shader);
  gles::GLint ok = 0;
  g.GetShaderiv(shader, gles::kCompileStatus, &ok);
  if (!ok) {
    gles::GLint log_len = 0;
    g.GetShaderiv(shader, gles::kInfoLogLength, &log_len);
    std::string log(static_cast<std::size_t>(std::max(1, log_len)), '\0');
    g.GetShaderInfoLog(shader, log_len, nullptr, log.data());
    g.DeleteShader(shader);
    throw std::runtime_error("rhi(GLES32): shader compile failed for '" + name + "': " + log);
  }
  return shader;
}

inline std::uint32_t clamp_samples(SampleCount s) {
  const int want = static_cast<int>(s);
  const int max_s = gles::caps().max_samples;
  if (want <= 1 || max_s <= 1) return 1;
  return static_cast<std::uint32_t>(std::min(want, max_s));
}

} // namespace detail

export class Device;
export class CommandList;
export class Pipeline;
export class RenderTarget;
export class PresentTarget;
export class Texture;

export class PassRef {
public:
  PassRef() = default;
  [[nodiscard]] SampleCount samples() const noexcept { return samples_; }
  [[nodiscard]] bool has_depth() const noexcept { return depth_; }
  [[nodiscard]] explicit operator bool() const noexcept { return id_ != 0; }
  bool operator==(const PassRef &o) const noexcept { return id_ == o.id_ && samples_ == o.samples_ && depth_ == o.depth_; }

private:
  PassRef(SampleCount samples, bool depth, std::uint64_t id) : samples_(samples), depth_(depth), id_(id) {}
  static std::uint64_t next_id() noexcept {
    static std::atomic<std::uint64_t> counter{0};
    return ++counter;
  }
  SampleCount samples_{SampleCount::e1};
  bool depth_{false};
  std::uint64_t id_{0};
  friend class Pipeline;
  friend class CommandList;
  friend class RenderTarget;
  friend class PresentTarget;
  friend class Device;
};

export class TextureRef {
public:
  TextureRef() = default;
  [[nodiscard]] PixelFormat format() const noexcept { return format_; }
  [[nodiscard]] Extent2D extent() const noexcept { return extent_; }
  [[nodiscard]] explicit operator bool() const noexcept { return tex_ != 0; }
  bool operator==(const TextureRef &o) const noexcept { return tex_ == o.tex_ && target_ == o.target_; }

private:
  TextureRef(gles::GLuint tex, gles::GLenum target, PixelFormat format, Extent2D extent)
      : tex_(tex), target_(target), format_(format), extent_(extent) {}
  gles::GLuint tex_{0};
  gles::GLenum target_{gles::kTexture2d};
  PixelFormat format_{PixelFormat::Undefined};
  Extent2D extent_{};
  friend class CommandList;
  friend class Texture;
  friend class RenderTarget;
  friend TextureRef texture_ref(const auroreengine::texture &);
};

export class Buffer {
public:
  Buffer() = default;
  Buffer(const Buffer &) = delete;
  Buffer &operator=(const Buffer &) = delete;
  Buffer(Buffer &&o) noexcept { *this = std::move(o); }
  Buffer &operator=(Buffer &&o) noexcept {
    if (this != &o) {
      reset();
      gl_buf_ = std::exchange(o.gl_buf_, 0u);
      target_ = o.target_;
      usage_ = o.usage_;
      memory_ = o.memory_;
      cpu_ = std::move(o.cpu_);
      size_ = std::exchange(o.size_, 0);
      dirty_ = std::exchange(o.dirty_, false);
    }
    return *this;
  }
  ~Buffer() { reset(); }

  [[nodiscard]] std::size_t size() const noexcept { return size_; }
  [[nodiscard]] void *mapped() const noexcept { return cpu_.empty() ? nullptr : const_cast<std::byte *>(cpu_.data()); }
  [[nodiscard]] std::span<std::byte> bytes() const noexcept {
    return {static_cast<std::byte *>(mapped()), cpu_.empty() ? 0 : size_};
  }
  [[nodiscard]] explicit operator bool() const noexcept { return size_ != 0; }

  void write(std::size_t offset, const void *data, std::size_t size) {
    if (cpu_.empty()) throw std::logic_error("rhi::Buffer::write on an unmapped buffer");
    if (offset + size > size_) throw std::out_of_range("rhi::Buffer::write out of range");
    std::memcpy(cpu_.data() + offset, data, size);
    if (gl_buf_) {
      auto &g = gles::gl();
      g.BindBuffer(gles::kCopyWriteBuffer, gl_buf_);
      g.BufferSubData(gles::kCopyWriteBuffer, static_cast<gles::GLintptr>(offset),
                      static_cast<gles::GLsizeiptr>(size), cpu_.data() + offset);
      dirty_ = false;
    } else {
      dirty_ = true;
    }
  }
  void flush(std::size_t offset = 0, std::size_t size = 0) {
    if (!gl_buf_ || cpu_.empty()) return;
    const std::size_t sz = size ? std::min(size, size_ - offset) : (size_ - offset);
    if (sz == 0) return;
    auto &g = gles::gl();
    g.BindBuffer(gles::kCopyWriteBuffer, gl_buf_);
    g.BufferSubData(gles::kCopyWriteBuffer, static_cast<gles::GLintptr>(offset),
                    static_cast<gles::GLsizeiptr>(sz), cpu_.data() + offset);
    dirty_ = false;
  }
  void invalidate() noexcept {}
  template <typename T> void write(const T &value, std::size_t offset = 0) { write(offset, &value, sizeof(T)); }

  void reset() noexcept {
    if (gl_buf_ && gles::gl().DeleteBuffers) gles::gl().DeleteBuffers(1, &gl_buf_);
    gl_buf_ = 0;
    cpu_.clear();
    size_ = 0;
    dirty_ = false;
  }

private:
  void sync_if_dirty() const {
    if (gl_buf_ && dirty_ && !cpu_.empty()) {
      auto &g = gles::gl();
      g.BindBuffer(gles::kCopyWriteBuffer, gl_buf_);
      g.BufferSubData(gles::kCopyWriteBuffer, 0, static_cast<gles::GLsizeiptr>(size_), cpu_.data());
      dirty_ = false;
    }
  }

  gles::GLuint gl_buf_{0};
  gles::GLenum target_{gles::kArrayBuffer};
  BufferUsageFlags usage_{};
  MemoryHint memory_{MemoryHint::GpuOnly};
  mutable std::vector<std::byte> cpu_{};
  std::size_t size_{0};
  mutable bool dirty_{false};
  friend class Device;
  friend class CommandList;
};

export class Sampler {
public:
  Sampler() = default;
  Sampler(const Sampler &) = delete;
  Sampler &operator=(const Sampler &) = delete;
  Sampler(Sampler &&o) noexcept : sampler_(std::exchange(o.sampler_, 0u)) {}
  Sampler &operator=(Sampler &&o) noexcept {
    if (this != &o) {
      if (sampler_ && gles::gl().DeleteSamplers) gles::gl().DeleteSamplers(1, &sampler_);
      sampler_ = std::exchange(o.sampler_, 0u);
    }
    return *this;
  }
  ~Sampler() {
    if (sampler_ && gles::gl().DeleteSamplers) gles::gl().DeleteSamplers(1, &sampler_);
  }
  [[nodiscard]] explicit operator bool() const noexcept { return sampler_ != 0; }

private:
  gles::GLuint sampler_{0};
  friend class Device;
  friend class CommandList;
};

export struct TextureDesc {
  Extent2D extent{};
  PixelFormat format{PixelFormat::RGBA8Unorm};
  TextureUsageFlags usage{TextureUsageFlags(TextureUsage::Sampled) | TextureUsage::TransferDst};
  SampleCount samples{SampleCount::e1};
  std::uint32_t mip_levels{1};
  bool cube{false};
  Swizzle swizzle{Swizzle::Identity};
  PixelFormat view_format{PixelFormat::Undefined};
  std::string debug_name{};
};

export constexpr std::uint32_t full_mip_count(Extent2D e) {
  std::uint32_t levels = 1;
  for (std::uint32_t m = std::max(e.width, e.height); m > 1; m >>= 1) ++levels;
  return levels;
}

export class Texture {
public:
  Texture() = default;
  Texture(const Texture &) = delete;
  Texture &operator=(const Texture &) = delete;
  Texture(Texture &&o) noexcept { *this = std::move(o); }
  Texture &operator=(Texture &&o) noexcept {
    if (this != &o) {
      reset();
      tex_ = std::exchange(o.tex_, 0u);
      view_tex_ = std::exchange(o.view_tex_, 0u);
      alias_tex_ = std::exchange(o.alias_tex_, 0u);
      target_ = o.target_;
      desc_ = std::move(o.desc_);
    }
    return *this;
  }
  ~Texture() { reset(); }

  [[nodiscard]] TextureRef ref() const noexcept {
    const gles::GLuint sampled = view_tex_ ? view_tex_ : (alias_tex_ ? alias_tex_ : tex_);
    const PixelFormat fmt = desc_.view_format != PixelFormat::Undefined ? desc_.view_format : desc_.format;
    return TextureRef(sampled, target_, fmt, desc_.extent);
  }
  [[nodiscard]] Extent2D extent() const noexcept { return desc_.extent; }
  [[nodiscard]] PixelFormat format() const noexcept { return desc_.format; }
  [[nodiscard]] const TextureDesc &desc() const noexcept { return desc_; }
  [[nodiscard]] explicit operator bool() const noexcept { return tex_ != 0; }

  void reset() noexcept {
    auto &g = gles::gl();
    if (g.DeleteTextures) {
      if (view_tex_) g.DeleteTextures(1, &view_tex_);
      if (alias_tex_) g.DeleteTextures(1, &alias_tex_);
      if (tex_) g.DeleteTextures(1, &tex_);
    }
    view_tex_ = alias_tex_ = tex_ = 0;
  }

private:
  gles::GLuint tex_{0};
  gles::GLuint view_tex_{0};  // GL_OES_texture_view zero-copy alias
  gles::GLuint alias_tex_{0}; // fallback bit-preserving copy target
  gles::GLenum target_{gles::kTexture2d};
  TextureDesc desc_{};
  friend class Device;
  friend class CommandList;
  friend class RenderTarget;
  friend class PresentTarget;
};

export struct RenderTargetDesc {
  Extent2D extent{};
  PixelFormat color_format{PixelFormat::RGBA8Unorm};
  PixelFormat depth_format{PixelFormat::Undefined};
  SampleCount samples{SampleCount::e1};
  LoadOp color_load{LoadOp::Clear};
  LoadOp depth_load{LoadOp::Clear};
  PixelFormat sampled_format{PixelFormat::Undefined};
  TextureUsageFlags color_usage{};
  bool depth_on_demand{false};
  std::string debug_name{};
};

export class RenderTarget {
public:
  RenderTarget() = default;
  RenderTarget(const RenderTarget &) = delete;
  RenderTarget &operator=(const RenderTarget &) = delete;
  RenderTarget(RenderTarget &&o) noexcept { *this = std::move(o); }
  RenderTarget &operator=(RenderTarget &&o) noexcept {
    if (this != &o) {
      reset();
      desc_ = std::move(o.desc_);
      color_ = std::move(o.color_);
      fbo_ = std::exchange(o.fbo_, 0u);
      depth_fbo_ = std::exchange(o.depth_fbo_, 0u);
      resolve_fbo_ = std::exchange(o.resolve_fbo_, 0u);
      msaa_color_rbo_ = std::exchange(o.msaa_color_rbo_, 0u);
      depth_rbo_ = std::exchange(o.depth_rbo_, 0u);
      use_ext_msaa_ = std::exchange(o.use_ext_msaa_, false);
      effective_samples_ = std::exchange(o.effective_samples_, 1u);
      pass_id_ = std::exchange(o.pass_id_, 0u);
      depth_pass_id_ = std::exchange(o.depth_pass_id_, 0u);
    }
    return *this;
  }
  ~RenderTarget() { reset(); }

  [[nodiscard]] PassRef pass() const noexcept { return depth_pass_id_ ? depth_pass() : color_pass(); }
  [[nodiscard]] PassRef color_pass() const noexcept { return PassRef(desc_.samples, false, pass_id_); }
  [[nodiscard]] PassRef depth_pass() const noexcept { return PassRef(desc_.samples, true, depth_pass_id_); }
  [[nodiscard]] bool depth_ready() const noexcept { return depth_fbo_ != 0; }
  [[nodiscard]] TextureRef color() const noexcept { return color_.ref(); }
  [[nodiscard]] Extent2D extent() const noexcept { return desc_.extent; }
  [[nodiscard]] const RenderTargetDesc &desc() const noexcept { return desc_; }
  [[nodiscard]] explicit operator bool() const noexcept { return fbo_ != 0; }

  void reset() noexcept {
    auto &g = gles::gl();
    if (g.DeleteFramebuffers) {
      if (fbo_) g.DeleteFramebuffers(1, &fbo_);
      if (depth_fbo_) g.DeleteFramebuffers(1, &depth_fbo_);
      if (resolve_fbo_) g.DeleteFramebuffers(1, &resolve_fbo_);
    }
    if (g.DeleteRenderbuffers) {
      if (msaa_color_rbo_) g.DeleteRenderbuffers(1, &msaa_color_rbo_);
      if (depth_rbo_) g.DeleteRenderbuffers(1, &depth_rbo_);
    }
    fbo_ = depth_fbo_ = resolve_fbo_ = msaa_color_rbo_ = depth_rbo_ = 0;
    color_.reset();
  }

private:
  RenderTargetDesc desc_{};
  Texture color_{};
  gles::GLuint fbo_{0};
  gles::GLuint depth_fbo_{0};
  gles::GLuint resolve_fbo_{0};
  gles::GLuint msaa_color_rbo_{0};
  gles::GLuint depth_rbo_{0};
  bool use_ext_msaa_{false};
  std::uint32_t effective_samples_{1};
  std::uint64_t pass_id_{0}, depth_pass_id_{0};
  friend class Device;
  friend class CommandList;
  friend class PresentTarget;
};

export struct PresentTargetDesc {
  SampleCount samples{SampleCount::e1};
  const RenderTarget *share_msaa{nullptr};
  std::string debug_name{};
};

export class PresentTarget {
public:
  PresentTarget() = default;
  PresentTarget(PresentTarget &&) noexcept = default;
  PresentTarget &operator=(PresentTarget &&) noexcept = default;

  [[nodiscard]] PassRef pass() const noexcept { return target_.color_pass(); }
  [[nodiscard]] Extent2D extent() const noexcept { return target_.extent(); }
  [[nodiscard]] std::uint32_t image_count() const noexcept { return 1u; }
  [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(target_); }

  // Internal helpers for window::loop() presentation / readback.
  [[nodiscard]] gles::GLuint resolved_fbo() const noexcept {
    return target_.resolve_fbo_ ? target_.resolve_fbo_ : target_.fbo_;
  }
  [[nodiscard]] gles::GLuint color_texture() const noexcept { return target_.color_.tex_; }

private:
  PresentTargetDesc desc_{};
  RenderTarget target_{};
  friend class Device;
  friend class CommandList;
};

export struct PipelineDesc {
  ShaderBlob vertex{};
  ShaderBlob fragment{};
  std::vector<VertexBinding> vertex_bindings{};
  std::vector<VertexAttribute> vertex_attributes{};
  std::vector<BindingDesc> bindings{};
  std::uint32_t push_constant_size{0};
  ShaderStageFlags push_constant_stages{kGraphicsStages};
  Topology topology{Topology::TriangleList};
  bool primitive_restart{false};
  CullMode cull{CullMode::None};
  FrontFace front_face{FrontFace::CounterClockwise};
  bool depth_test{false};
  bool depth_write{false};
  CompareOp depth_compare{CompareOp::LessOrEqual};
  BlendState blend{};
  std::string debug_name{};
};

export class Pipeline {
public:
  Pipeline() = default;
  Pipeline(const Pipeline &) = delete;
  Pipeline &operator=(const Pipeline &) = delete;
  Pipeline(Pipeline &&o) noexcept { *this = std::move(o); }
  Pipeline &operator=(Pipeline &&o) noexcept {
    if (this != &o) {
      reset();
      program_ = std::exchange(o.program_, 0u);
      vao_ = std::exchange(o.vao_, 0u);
      base_instance_loc_ = std::exchange(o.base_instance_loc_, -1);
      binding_strides_ = o.binding_strides_;
      binding_per_instance_ = o.binding_per_instance_;
      binding_mask_ = std::exchange(o.binding_mask_, 0u);
      desc_ = std::move(o.desc_);
    }
    return *this;
  }
  ~Pipeline() { reset(); }

  void prepare(std::span<const PassRef>) {}
  void prepare(std::initializer_list<PassRef>) {}
  [[nodiscard]] bool prepared_for(PassRef) const noexcept { return program_ != 0; }
  [[nodiscard]] explicit operator bool() const noexcept { return program_ != 0; }
  [[nodiscard]] const PipelineDesc &desc() const noexcept { return desc_; }

  void reset() noexcept {
    auto &g = gles::gl();
    if (vao_ && g.DeleteVertexArrays) g.DeleteVertexArrays(1, &vao_);
    if (program_ && g.DeleteProgram) g.DeleteProgram(program_);
    vao_ = 0;
    program_ = 0;
    base_instance_loc_ = -1;
    binding_mask_ = 0;
  }

private:
  gles::GLuint program_{0};
  gles::GLuint vao_{0};
  gles::GLint base_instance_loc_{-1};
  std::array<std::uint32_t, 8> binding_strides_{};
  std::array<bool, 8> binding_per_instance_{};
  std::uint32_t binding_mask_{0};
  PipelineDesc desc_{};
  friend class Device;
  friend class CommandList;
};

export class CommandList {
public:
  static constexpr std::uint32_t kMaxBindings = 16;

  void begin_pass(RenderTarget &target, std::span<const ClearValue> clears = {}, bool with_depth = true);
  void begin_pass(PresentTarget &target, std::uint32_t /*image*/, ClearValue clear = {});
  void end_pass();

  void set_viewport(const Viewport &v) {
    auto &g = gles::gl();
    g.Viewport(static_cast<gles::GLint>(v.x), static_cast<gles::GLint>(v.y),
               static_cast<gles::GLsizei>(v.width), static_cast<gles::GLsizei>(v.height));
  }
  void set_scissor(const Rect2D &r) {
    auto &g = gles::gl();
    g.Enable(gles::kScissorTest);
    g.Scissor(r.offset.x, r.offset.y, static_cast<gles::GLsizei>(r.extent.width),
              static_cast<gles::GLsizei>(r.extent.height));
  }
  void set_viewport_scissor(Extent2D e) {
    set_viewport(Viewport::full(e));
    set_scissor(Rect2D{{0, 0}, e});
  }

  void bind_pipeline(Pipeline &pipeline);
  void push_constants(const void *data, std::uint32_t size, std::uint32_t offset = 0);
  template <typename T> void push_constants(const T &value) {
    push_constants(&value, static_cast<std::uint32_t>(sizeof(T)));
  }

  void bind_uniform(std::uint32_t binding, const Buffer &buffer, std::size_t offset = 0, std::size_t range = 0);
  void bind_storage(std::uint32_t binding, const Buffer &buffer, std::size_t offset = 0, std::size_t range = 0) {
    bind_uniform(binding, buffer, offset, range);
  }
  void bind_uniform_data(std::uint32_t binding, const void *data, std::size_t size);
  template <typename T> void bind_uniform_data(std::uint32_t binding, const T &value) {
    bind_uniform_data(binding, &value, sizeof(T));
  }
  void bind_storage_data(std::uint32_t binding, const void *data, std::size_t size) {
    bind_uniform_data(binding, data, size);
  }
  void bind_texture(std::uint32_t binding, TextureRef texture, const Sampler &sampler);

  void bind_vertex_data(std::uint32_t slot, const void *data, std::size_t size);
  void bind_vertex_buffer(std::uint32_t slot, const Buffer &buffer, std::size_t offset = 0);
  void bind_index_buffer(const Buffer &buffer, IndexType type, std::size_t offset = 0);

  void draw(std::uint32_t vertices, std::uint32_t instances = 1, std::uint32_t first_vertex = 0,
            std::uint32_t first_instance = 0);
  void draw_indexed(std::uint32_t indices, std::uint32_t instances = 1, std::uint32_t first_index = 0,
                    std::int32_t vertex_offset = 0, std::uint32_t first_instance = 0);

  void upload(Texture &texture, const Buffer &staging, std::span<const TextureUpload> regions,
              bool generate_mips = false);
  void upload(Texture &texture, const Buffer &staging, std::initializer_list<TextureUpload> regions,
              bool generate_mips = false) {
    upload(texture, staging, std::span<const TextureUpload>(regions.begin(), regions.size()), generate_mips);
  }
  void upload(RenderTarget &target, const Buffer &staging, std::initializer_list<TextureUpload> regions) {
    upload(target.color_, staging, std::span<const TextureUpload>(regions.begin(), regions.size()));
  }
  void upload(auroreengine::texture &texture, const Buffer &staging);
  void upload(auroreengine::texture &texture, const Buffer &staging, std::span<const TextureUpload> regions);
  void copy(const RenderTarget &source, auroreengine::texture &destination);
  void read_back(const Texture &texture, Buffer &destination);
  void read_back(const RenderTarget &target, Buffer &destination) { read_back(target.color_, destination); }
  void read_back(const auroreengine::texture &texture, Buffer &destination);

  [[nodiscard]] PassRef pass() const noexcept;
  [[nodiscard]] Extent2D extent() const noexcept;
  [[nodiscard]] PresentTarget *last_present() const noexcept;

private:
  explicit CommandList(Device &device) : device_(&device) {}
  void flush(const char *what, std::uint32_t first_instance);

  // CommandList is a lightweight handle like vk::CommandBuffer; all mutable
  // recording/GL state lives on Device so copied CommandLists stay coherent.
  Device *device_{};
  friend class Device;
};

export class Device {
public:
  Device() {
    auto &g = gles::gl();
    ubo_align_ = static_cast<std::size_t>(std::max(16, gles::caps().ubo_offset_alignment));
    g.GenBuffers(1, &push_ubo_);
    g.BindBuffer(gles::kUniformBuffer, push_ubo_);
    g.BufferData(gles::kUniformBuffer, static_cast<gles::GLsizeiptr>(kPushConstantCapacity), nullptr, gles::kDynamicDraw);
    g.GenBuffers(1, &transient_buf_);
    g.BindBuffer(gles::kCopyWriteBuffer, transient_buf_);
    g.BufferData(gles::kCopyWriteBuffer, static_cast<gles::GLsizeiptr>(kTransientChunkSize), nullptr, gles::kStreamDraw);
    g.GenFramebuffers(1, &scratch_fbo_);
  }
  Device(const Device &) = delete;
  Device &operator=(const Device &) = delete;
  ~Device() {
    auto &g = gles::gl();
    gles::drain_deferred_deletes();
    if (push_ubo_ && g.DeleteBuffers) g.DeleteBuffers(1, &push_ubo_);
    if (transient_buf_ && g.DeleteBuffers) g.DeleteBuffers(1, &transient_buf_);
    for (auto b : extra_transient_bufs_)
      if (b && g.DeleteBuffers) g.DeleteBuffers(1, &b);
    if (scratch_fbo_ && g.DeleteFramebuffers) g.DeleteFramebuffers(1, &scratch_fbo_);
  }

  class Submission {
  public:
    Submission() = default;
    void wait() { if (gles::gl().Finish) gles::gl().Finish(); }
    [[nodiscard]] bool done() const noexcept { return true; }
  };

  template <typename Record> [[nodiscard]] Submission submit(Record &&record) {
    CommandList list = begin_commands();
    std::forward<Record>(record)(list);
    if (gles::gl().Flush) gles::gl().Flush();
    return {};
  }
  template <typename Record> void execute(Record &&record) {
    CommandList list = begin_commands();
    std::forward<Record>(record)(list);
    if (gles::gl().Finish) gles::gl().Finish();
  }

  [[nodiscard]] CommandList begin_commands() {
    state_ = {};
    return CommandList(*this);
  }

  struct MemoryBudget { std::uint64_t usage{}, budget{}; };
  [[nodiscard]] MemoryBudget memory_budget() const noexcept { return {}; }
  [[nodiscard]] std::size_t non_coherent_atom_size() const noexcept { return 64; }

  void begin_frame(std::uint32_t /*slot*/) {
    gles::drain_deferred_deletes();
    auto &g = gles::gl();
    transient_used_ = 0;
    transient_chunk_idx_ = 0;
    g.BindBuffer(gles::kCopyWriteBuffer, transient_buf_);
    g.BufferData(gles::kCopyWriteBuffer, static_cast<gles::GLsizeiptr>(kTransientChunkSize), nullptr, gles::kStreamDraw);
  }

  [[nodiscard]] Buffer create_buffer(std::size_t size, BufferUsageFlags usage, MemoryHint memory,
                                     const std::string &debug_name = {}) {
    Buffer out;
    out.size_ = size;
    out.usage_ = usage;
    out.memory_ = memory;
    if (memory != MemoryHint::GpuOnly) out.cpu_.resize(size);
    const bool needs_gl = usage.has(BufferUsage::Vertex) || usage.has(BufferUsage::Index) ||
                          usage.has(BufferUsage::Uniform) || usage.has(BufferUsage::Storage);
    if (needs_gl && size > 0) {
      auto &g = gles::gl();
      out.target_ = usage.has(BufferUsage::Index) ? gles::kElementArrayBuffer
                    : usage.has(BufferUsage::Uniform) ? gles::kUniformBuffer
                    : usage.has(BufferUsage::Storage) ? gles::kShaderStorageBuffer
                                                      : gles::kArrayBuffer;
      g.GenBuffers(1, &out.gl_buf_);
      g.BindBuffer(gles::kCopyWriteBuffer, out.gl_buf_);
      g.BufferData(gles::kCopyWriteBuffer, static_cast<gles::GLsizeiptr>(size), nullptr,
                   memory == MemoryHint::GpuOnly ? gles::kStaticDraw : gles::kDynamicDraw);
      gles::set_object_label(gles::kObjectBuffer, out.gl_buf_, debug_name);
    }
    return out;
  }

  [[nodiscard]] Sampler create_sampler(const SamplerDesc &d) {
    auto &g = gles::gl();
    Sampler out;
    g.GenSamplers(1, &out.sampler_);
    g.SamplerParameteri(out.sampler_, gles::kTextureMagFilter,
                        static_cast<gles::GLint>(d.mag_filter == Filter::Nearest ? gles::kNearest : gles::kLinear));
    g.SamplerParameteri(out.sampler_, gles::kTextureMinFilter,
                        static_cast<gles::GLint>(detail::to_gl_min_filter(d.min_filter, d.mipmap_mode, d.max_lod)));
    g.SamplerParameteri(out.sampler_, gles::kTextureWrapS, static_cast<gles::GLint>(detail::to_gl(d.address_u)));
    g.SamplerParameteri(out.sampler_, gles::kTextureWrapT, static_cast<gles::GLint>(detail::to_gl(d.address_v)));
    g.SamplerParameteri(out.sampler_, gles::kTextureWrapR, static_cast<gles::GLint>(detail::to_gl(d.address_w)));
    g.SamplerParameterf(out.sampler_, gles::kTextureMinLod, d.min_lod);
    g.SamplerParameterf(out.sampler_, gles::kTextureMaxLod, d.max_lod);
    if (d.max_anisotropy > 1.0F && gles::caps().texture_filter_anisotropic) {
      g.SamplerParameterf(out.sampler_, gles::kTextureMaxAnisotropyExt,
                          std::min(d.max_anisotropy, gles::caps().max_anisotropy));
    }
    return out;
  }

  [[nodiscard]] Texture create_texture(TextureDesc d) {
    auto &g = gles::gl();
    Texture out;
    if (d.mip_levels == 0) d.mip_levels = full_mip_count(d.extent);
    out.target_ = d.cube ? gles::kTextureCubeMap : gles::kTexture2d;
    const auto fmt = detail::to_gl(d.format);
    g.ActiveTexture(gles::kTexture0 + 15);
    g.GenTextures(1, &out.tex_);
    g.BindTexture(out.target_, out.tex_);
    g.TexStorage2D(out.target_, static_cast<gles::GLsizei>(d.mip_levels), fmt.internal,
                   static_cast<gles::GLsizei>(d.extent.width), static_cast<gles::GLsizei>(d.extent.height));
    g.TexParameteri(out.target_, gles::kTextureMinFilter,
                    static_cast<gles::GLint>(d.mip_levels > 1 ? gles::kLinearMipmapLinear : gles::kLinear));
    g.TexParameteri(out.target_, gles::kTextureMagFilter, static_cast<gles::GLint>(gles::kLinear));
    g.TexParameteri(out.target_, gles::kTextureWrapS, static_cast<gles::GLint>(gles::kClampToEdge));
    g.TexParameteri(out.target_, gles::kTextureWrapT, static_cast<gles::GLint>(gles::kClampToEdge));
    detail::apply_swizzle(out.target_, d.swizzle);
    gles::set_object_label(gles::kObjectTexture, out.tex_, d.debug_name);

    const bool reinterpreted = d.view_format != PixelFormat::Undefined && d.view_format != d.format;
    if (reinterpreted) {
      const auto vfmt = detail::to_gl(d.view_format);
      if (gles::caps().texture_view && !d.cube) {
        g.GenTextures(1, &out.view_tex_);
        g.TextureViewOES(out.view_tex_, gles::kTexture2d, out.tex_, vfmt.internal, 0, d.mip_levels, 0, 1);
        g.BindTexture(gles::kTexture2d, out.view_tex_);
        detail::apply_swizzle(gles::kTexture2d, d.swizzle);
      } else {
        g.GenTextures(1, &out.alias_tex_);
        g.BindTexture(out.target_, out.alias_tex_);
        g.TexStorage2D(out.target_, static_cast<gles::GLsizei>(d.mip_levels), vfmt.internal,
                       static_cast<gles::GLsizei>(d.extent.width), static_cast<gles::GLsizei>(d.extent.height));
        g.TexParameteri(out.target_, gles::kTextureMinFilter, static_cast<gles::GLint>(gles::kLinear));
        g.TexParameteri(out.target_, gles::kTextureMagFilter, static_cast<gles::GLint>(gles::kLinear));
        detail::apply_swizzle(out.target_, d.swizzle);
      }
    }
    out.desc_ = std::move(d);
    return out;
  }

  [[nodiscard]] RenderTarget create_render_target(RenderTargetDesc d, RenderTarget *reuse = nullptr) {
    auto &g = gles::gl();
    RenderTarget rt;
    const std::uint32_t samples = detail::clamp_samples(d.samples);
    const bool msaa = samples > 1;
    const bool depth = d.depth_format != PixelFormat::Undefined;
    rt.effective_samples_ = samples;
    rt.use_ext_msaa_ = msaa && gles::caps().multisampled_render_to_texture;
    rt.color_ = create_texture({.extent = d.extent, .format = d.color_format,
                                .usage = d.color_usage | TextureUsage::Sampled | TextureUsage::ColorAttachment,
                                .view_format = d.sampled_format, .debug_name = d.debug_name + " Color"});

    g.GenFramebuffers(1, &rt.fbo_);
    g.BindFramebuffer(gles::kFramebuffer, rt.fbo_);
    if (rt.use_ext_msaa_) {
      g.FramebufferTexture2DMultisampleEXT(gles::kFramebuffer, gles::kColorAttachment0, gles::kTexture2d,
                                           rt.color_.tex_, 0, static_cast<gles::GLsizei>(samples));
    } else if (msaa) {
      const auto cfmt = detail::to_gl(d.color_format);
      g.GenRenderbuffers(1, &rt.msaa_color_rbo_);
      g.BindRenderbuffer(gles::kRenderbuffer, rt.msaa_color_rbo_);
      g.RenderbufferStorageMultisample(gles::kRenderbuffer, static_cast<gles::GLsizei>(samples), cfmt.internal,
                                       static_cast<gles::GLsizei>(d.extent.width),
                                       static_cast<gles::GLsizei>(d.extent.height));
      g.FramebufferRenderbuffer(gles::kFramebuffer, gles::kColorAttachment0, gles::kRenderbuffer, rt.msaa_color_rbo_);
      g.GenFramebuffers(1, &rt.resolve_fbo_);
      g.BindFramebuffer(gles::kFramebuffer, rt.resolve_fbo_);
      g.FramebufferTexture2D(gles::kFramebuffer, gles::kColorAttachment0, gles::kTexture2d, rt.color_.tex_, 0);
      g.BindFramebuffer(gles::kFramebuffer, rt.fbo_);
    } else {
      g.FramebufferTexture2D(gles::kFramebuffer, gles::kColorAttachment0, gles::kTexture2d, rt.color_.tex_, 0);
    }
    const gles::GLenum status = g.CheckFramebufferStatus(gles::kFramebuffer);
    if (status != gles::kFramebufferComplete) {
      spdlog::error("rhi(GLES32): incomplete framebuffer '{}' (status=0x{:x})", d.debug_name, status);
      throw std::runtime_error("rhi(GLES32): incomplete framebuffer '" + d.debug_name + "'");
    }
    g.BindFramebuffer(gles::kFramebuffer, 0);
    gles::set_object_label(gles::kObjectFramebuffer, rt.fbo_, d.debug_name);

    rt.pass_id_ = (reuse && reuse->pass_id_) ? reuse->pass_id_ : PassRef::next_id();
    if (depth) rt.depth_pass_id_ = (reuse && reuse->depth_pass_id_) ? reuse->depth_pass_id_ : PassRef::next_id();
    rt.desc_ = std::move(d);
    if (depth && !rt.desc_.depth_on_demand) ensure_depth(rt);
    return rt;
  }

  void ensure_depth(RenderTarget &rt) {
    const auto &d = rt.desc_;
    if (d.depth_format == PixelFormat::Undefined) throw std::logic_error("rhi: render target has no depth format");
    if (rt.depth_fbo_) return;
    auto &g = gles::gl();
    const auto dfmt = detail::to_gl(d.depth_format);
    const gles::GLenum attach = d.depth_format == PixelFormat::D24S8 ? gles::kDepthStencilAttachment : gles::kDepthAttachment;
    g.GenRenderbuffers(1, &rt.depth_rbo_);
    g.BindRenderbuffer(gles::kRenderbuffer, rt.depth_rbo_);
    if (rt.use_ext_msaa_) {
      g.RenderbufferStorageMultisampleEXT(gles::kRenderbuffer, static_cast<gles::GLsizei>(rt.effective_samples_),
                                          dfmt.internal, static_cast<gles::GLsizei>(d.extent.width),
                                          static_cast<gles::GLsizei>(d.extent.height));
    } else if (rt.effective_samples_ > 1) {
      g.RenderbufferStorageMultisample(gles::kRenderbuffer, static_cast<gles::GLsizei>(rt.effective_samples_),
                                       dfmt.internal, static_cast<gles::GLsizei>(d.extent.width),
                                       static_cast<gles::GLsizei>(d.extent.height));
    } else {
      g.RenderbufferStorage(gles::kRenderbuffer, dfmt.internal, static_cast<gles::GLsizei>(d.extent.width),
                            static_cast<gles::GLsizei>(d.extent.height));
    }
    g.GenFramebuffers(1, &rt.depth_fbo_);
    g.BindFramebuffer(gles::kFramebuffer, rt.depth_fbo_);
    if (rt.use_ext_msaa_) {
      g.FramebufferTexture2DMultisampleEXT(gles::kFramebuffer, gles::kColorAttachment0, gles::kTexture2d,
                                           rt.color_.tex_, 0, static_cast<gles::GLsizei>(rt.effective_samples_));
    } else if (rt.effective_samples_ > 1) {
      g.FramebufferRenderbuffer(gles::kFramebuffer, gles::kColorAttachment0, gles::kRenderbuffer, rt.msaa_color_rbo_);
    } else {
      g.FramebufferTexture2D(gles::kFramebuffer, gles::kColorAttachment0, gles::kTexture2d, rt.color_.tex_, 0);
    }
    g.FramebufferRenderbuffer(gles::kFramebuffer, attach, gles::kRenderbuffer, rt.depth_rbo_);
    const gles::GLenum status = g.CheckFramebufferStatus(gles::kFramebuffer);
    g.BindFramebuffer(gles::kFramebuffer, 0);
    if (status != gles::kFramebufferComplete)
      throw std::runtime_error("rhi(GLES32): incomplete depth framebuffer '" + d.debug_name + "'");
  }

  [[nodiscard]] PresentTarget create_present_target(Extent2D extent, PresentTargetDesc desc,
                                                    PresentTarget *reuse = nullptr) {
    PresentTarget out;
    out.desc_ = std::move(desc);
    out.target_ = create_render_target({
        .extent = extent,
        .color_format = PixelFormat::RGBA8Srgb,
        .samples = out.desc_.samples,
        .color_load = LoadOp::Clear,
        .debug_name = out.desc_.debug_name + " Present",
    }, reuse ? &reuse->target_ : nullptr);
    return out;
  }

  [[nodiscard]] Pipeline create_pipeline(PipelineDesc d) {
    auto &g = gles::gl();
    Pipeline p;
    const gles::GLuint vs = detail::compile_shader(gles::kVertexShader, d.vertex.glsl, d.debug_name + " (vert)");
    gles::GLuint fs = 0;
    try {
      fs = detail::compile_shader(gles::kFragmentShader, d.fragment.glsl, d.debug_name + " (frag)");
    } catch (...) {
      g.DeleteShader(vs);
      throw;
    }
    p.program_ = g.CreateProgram();
    g.AttachShader(p.program_, vs);
    g.AttachShader(p.program_, fs);
    g.LinkProgram(p.program_);
    g.DetachShader(p.program_, vs);
    g.DetachShader(p.program_, fs);
    g.DeleteShader(vs);
    g.DeleteShader(fs);

    gles::GLint linked = 0;
    g.GetProgramiv(p.program_, gles::kLinkStatus, &linked);
    if (!linked) {
      gles::GLint log_len = 0;
      g.GetProgramiv(p.program_, gles::kInfoLogLength, &log_len);
      std::string log(static_cast<std::size_t>(std::max(1, log_len)), '\0');
      g.GetProgramInfoLog(p.program_, log_len, nullptr, log.data());
      p.reset();
      throw std::runtime_error("rhi(GLES32): program link failed for '" + d.debug_name + "': " + log);
    }
    gles::set_object_label(gles::kObjectProgram, p.program_, d.debug_name);

    // Bind push-constant uniform block(s) to kPushConstantBinding.
    std::vector<std::string> push_blocks;
    detail::collect_push_blocks(d.vertex.glsl, push_blocks);
    detail::collect_push_blocks(d.fragment.glsl, push_blocks);
    for (const auto &block_name : push_blocks) {
      const gles::GLuint idx = g.GetUniformBlockIndex(p.program_, block_name.c_str());
      if (idx != gles::kInvalidIndex) g.UniformBlockBinding(p.program_, idx, kPushConstantBinding);
    }
    p.base_instance_loc_ = g.GetUniformLocation(p.program_, "SPIRV_Cross_BaseInstance");

    // Pre-configure VAO with GLES 3.1+ separate vertex format.
    g.GenVertexArrays(1, &p.vao_);
    g.BindVertexArray(p.vao_);
    for (const auto &b : d.vertex_bindings) {
      if (b.binding >= p.binding_strides_.size()) throw std::out_of_range("rhi(GLES32): vertex binding out of range");
      p.binding_strides_[b.binding] = b.stride;
      p.binding_per_instance_[b.binding] = b.per_instance;
      p.binding_mask_ |= (1u << b.binding);
      g.VertexBindingDivisor(b.binding, b.per_instance ? 1u : 0u);
    }
    for (const auto &a : d.vertex_attributes) {
      const auto vf = detail::to_gl(a.format);
      g.EnableVertexAttribArray(a.location);
      if (vf.integer) g.VertexAttribIFormat(a.location, vf.count, vf.type, a.offset);
      else g.VertexAttribFormat(a.location, vf.count, vf.type, vf.normalized ? gles::kTrue : gles::kFalse, a.offset);
      g.VertexAttribBinding(a.location, a.binding);
    }
    g.BindVertexArray(0);

    p.desc_ = std::move(d);
    p.desc_.vertex.glsl = {};
    p.desc_.fragment.glsl = {};
    return p;
  }

private:
  struct Bound {
    gles::GLuint buffer{0};
    std::size_t offset{0};
    std::size_t range{0};
    gles::GLuint tex{0};
    gles::GLenum target{gles::kTexture2d};
    gles::GLuint sampler{0};
    bool operator==(const Bound &) const = default;
  };
  struct BoundVbo {
    gles::GLuint buffer{0};
    std::size_t offset{0};
  };
  struct CommandState {
    PassRef pass{};
    RenderTarget *active_target{nullptr};
    PresentTarget *active_present{nullptr};
    PresentTarget *last_present{nullptr};
    bool active_with_depth{false};
    Extent2D extent{};
    Pipeline *pipeline{nullptr};
    bool pipeline_dirty{true};
    std::array<Bound, CommandList::kMaxBindings> bound{};
    bool bindings_dirty{true};
    std::array<BoundVbo, 8> vbos{};
    bool vbos_dirty{true};
    gles::GLuint ibo{0};
    IndexType index_type{IndexType::UInt32};
    std::size_t ibo_offset{0};
    bool ibo_dirty{true};
    std::array<std::byte, kPushConstantCapacity> push_data{};
    std::uint32_t push_end{0};
    bool push_dirty{false};
    std::uint32_t last_first_instance{0};
  };

  struct TransientSlice {
    gles::GLuint buffer{0};
    std::size_t offset{0};
  };
  TransientSlice alloc_transient(const void *data, std::size_t size) {
    if (size > kTransientChunkSize) throw std::length_error("rhi(GLES32): transient upload exceeds chunk size");
    auto &g = gles::gl();
    std::size_t offset = (transient_used_ + ubo_align_ - 1) / ubo_align_ * ubo_align_;
    if (offset + size > kTransientChunkSize) {
      ++transient_chunk_idx_;
      if (transient_chunk_idx_ > extra_transient_bufs_.size()) {
        gles::GLuint buf = 0;
        g.GenBuffers(1, &buf);
        g.BindBuffer(gles::kCopyWriteBuffer, buf);
        g.BufferData(gles::kCopyWriteBuffer, static_cast<gles::GLsizeiptr>(kTransientChunkSize), nullptr, gles::kStreamDraw);
        extra_transient_bufs_.push_back(buf);
      } else {
        g.BindBuffer(gles::kCopyWriteBuffer, extra_transient_bufs_[transient_chunk_idx_ - 1]);
        g.BufferData(gles::kCopyWriteBuffer, static_cast<gles::GLsizeiptr>(kTransientChunkSize), nullptr, gles::kStreamDraw);
      }
      offset = 0;
    }
    const gles::GLuint buf = transient_chunk_idx_ == 0 ? transient_buf_ : extra_transient_bufs_[transient_chunk_idx_ - 1];
    g.BindBuffer(gles::kCopyWriteBuffer, buf);
    g.BufferSubData(gles::kCopyWriteBuffer, static_cast<gles::GLintptr>(offset), static_cast<gles::GLsizeiptr>(size), data);
    transient_used_ = offset + size;
    return {buf, offset};
  }

  gles::GLuint push_ubo_{0};
  gles::GLuint transient_buf_{0};
  std::vector<gles::GLuint> extra_transient_bufs_{};
  std::size_t transient_used_{0};
  std::size_t transient_chunk_idx_{0};
  gles::GLuint scratch_fbo_{0};
  std::size_t ubo_align_{256};
  CommandState state_{};
  friend class CommandList;
};

PassRef CommandList::pass() const noexcept { return device_->state_.pass; }
Extent2D CommandList::extent() const noexcept { return device_->state_.extent; }
PresentTarget *CommandList::last_present() const noexcept { return device_->state_.last_present; }

void CommandList::begin_pass(PresentTarget &target, std::uint32_t /*image*/, ClearValue clear) {
  device_->state_.active_present = &target;
  begin_pass(target.target_, std::span<const ClearValue>(&clear, 1), false);
}

void CommandList::begin_pass(RenderTarget &target, std::span<const ClearValue> clears, bool with_depth) {
  auto &s = device_->state_;
  if (s.pass) throw std::logic_error("rhi::CommandList::begin_pass while a pass is active");
  const bool depth = with_depth && target.depth_pass_id_ != 0;
  if (depth && !target.depth_fbo_)
    throw std::logic_error("rhi: depth pass of '" + target.desc_.debug_name + "' begun before ensure_depth()");
  auto &g = gles::gl();
  const gles::GLuint fbo = depth ? target.depth_fbo_ : target.fbo_;
  g.BindFramebuffer(gles::kFramebuffer, fbo);
  const gles::GLenum draw_buf = gles::kColorAttachment0;
  g.DrawBuffers(1, &draw_buf);

  gles::GLbitfield mask = 0;
  if (target.desc_.color_load == LoadOp::Clear) {
    const auto c = clears.empty() ? ClearValue{} : clears[0];
    g.ClearColor(c.color.f32[0], c.color.f32[1], c.color.f32[2], c.color.f32[3]);
    mask |= gles::kColorBufferBit;
  }
  if (depth && target.desc_.depth_load == LoadOp::Clear) {
    const auto d = clears.size() > 1 ? clears[1] : ClearValue::depth_stencil();
    g.ClearDepthf(d.depth_value);
    g.ClearStencil(static_cast<gles::GLint>(d.stencil_value));
    mask |= gles::kDepthBufferBit;
    if (target.desc_.depth_format == PixelFormat::D24S8) mask |= gles::kStencilBufferBit;
  }
  if (mask != 0) {
    // Vulkan render-pass clears ignore scissor, color mask and depth mask.
    g.Disable(gles::kScissorTest);
    g.ColorMask(gles::kTrue, gles::kTrue, gles::kTrue, gles::kTrue);
    g.DepthMask(gles::kTrue);
    g.Clear(mask);
  }

  s.active_target = &target;
  s.active_with_depth = depth;
  s.pass = depth ? target.depth_pass() : target.color_pass();
  s.extent = target.desc_.extent;
  s.pipeline = nullptr;
  s.pipeline_dirty = true;
  s.bindings_dirty = true;
  s.vbos_dirty = true;
  s.ibo_dirty = true;
  set_viewport_scissor(s.extent);
}

void CommandList::end_pass() {
  auto &s = device_->state_;
  if (!s.pass) throw std::logic_error("rhi::CommandList::end_pass without an active pass");
  auto &g = gles::gl();
  if (s.active_target) {
    auto &rt = *s.active_target;
    const gles::GLuint active_fbo = s.active_with_depth ? rt.depth_fbo_ : rt.fbo_;
    if (!rt.use_ext_msaa_ && rt.effective_samples_ > 1 && rt.resolve_fbo_) {
      g.Disable(gles::kScissorTest);
      g.BindFramebuffer(gles::kReadFramebuffer, active_fbo);
      g.BindFramebuffer(gles::kDrawFramebuffer, rt.resolve_fbo_);
      g.BlitFramebuffer(0, 0, static_cast<gles::GLint>(rt.desc_.extent.width),
                        static_cast<gles::GLint>(rt.desc_.extent.height), 0, 0,
                        static_cast<gles::GLint>(rt.desc_.extent.width),
                        static_cast<gles::GLint>(rt.desc_.extent.height), gles::kColorBufferBit, gles::kNearest);
      gles::GLenum inv[2]{gles::kColorAttachment0,
                          rt.desc_.depth_format == PixelFormat::D24S8 ? gles::kDepthStencilAttachment : gles::kDepthAttachment};
      g.InvalidateFramebuffer(gles::kReadFramebuffer, s.active_with_depth ? 2 : 1, inv);
    } else if (s.active_with_depth) {
      const gles::GLenum inv =
          rt.desc_.depth_format == PixelFormat::D24S8 ? gles::kDepthStencilAttachment : gles::kDepthAttachment;
      g.InvalidateFramebuffer(gles::kFramebuffer, 1, &inv);
    }
    if (rt.color_.alias_tex_) {
      g.CopyImageSubData(rt.color_.tex_, gles::kTexture2d, 0, 0, 0, 0,
                         rt.color_.alias_tex_, gles::kTexture2d, 0, 0, 0, 0,
                         static_cast<gles::GLsizei>(rt.desc_.extent.width),
                         static_cast<gles::GLsizei>(rt.desc_.extent.height), 1);
    }
  }
  g.BindFramebuffer(gles::kFramebuffer, 0);
  if (s.active_present) s.last_present = s.active_present;
  s.active_present = nullptr;
  s.active_target = nullptr;
  s.active_with_depth = false;
  s.pass = {};
  s.pipeline = nullptr;
}

void CommandList::bind_pipeline(Pipeline &pipeline) {
  auto &s = device_->state_;
  if (s.pipeline == &pipeline) return;
  s.pipeline = &pipeline;
  s.pipeline_dirty = true;
  s.bindings_dirty = true;
  s.vbos_dirty = true;
  s.ibo_dirty = true;
}

void CommandList::push_constants(const void *data, std::uint32_t size, std::uint32_t offset) {
  auto &s = device_->state_;
  if (!s.pipeline) throw std::logic_error("rhi::CommandList::push_constants before bind_pipeline");
  if (offset + size > kPushConstantCapacity)
    throw std::out_of_range("rhi(GLES32): push constants exceed buffer capacity");
  std::memcpy(s.push_data.data() + offset, data, size);
  s.push_end = std::max<std::uint32_t>(s.push_end, offset + size);
  s.push_dirty = true;
}

void CommandList::bind_uniform(std::uint32_t binding, const Buffer &buffer, std::size_t offset, std::size_t range) {
  if (binding >= kMaxBindings) throw std::out_of_range("rhi: binding index exceeds kMaxBindings");
  buffer.sync_if_dirty();
  auto &s = device_->state_;
  const Device::Bound b{.buffer = buffer.gl_buf_, .offset = offset, .range = range ? range : buffer.size_ - offset};
  if (s.bound[binding] == b) return;
  s.bound[binding] = b;
  s.bindings_dirty = true;
}

void CommandList::bind_texture(std::uint32_t binding, TextureRef texture, const Sampler &sampler) {
  if (!texture) throw std::invalid_argument("rhi: bind_texture with an empty TextureRef");
  if (binding >= kMaxBindings) throw std::out_of_range("rhi: binding index exceeds kMaxBindings");
  auto &s = device_->state_;
  const Device::Bound b{.tex = texture.tex_, .target = texture.target_, .sampler = sampler.sampler_};
  if (s.bound[binding] == b) return;
  s.bound[binding] = b;
  s.bindings_dirty = true;
}

void CommandList::bind_vertex_buffer(std::uint32_t slot, const Buffer &buffer, std::size_t offset) {
  auto &s = device_->state_;
  if (slot >= s.vbos.size()) throw std::out_of_range("rhi: vertex slot out of range");
  buffer.sync_if_dirty();
  s.vbos[slot] = {buffer.gl_buf_, offset};
  s.vbos_dirty = true;
}

void CommandList::bind_index_buffer(const Buffer &buffer, IndexType type, std::size_t offset) {
  auto &s = device_->state_;
  buffer.sync_if_dirty();
  s.ibo = buffer.gl_buf_;
  s.index_type = type;
  s.ibo_offset = offset;
  s.ibo_dirty = true;
}

void CommandList::bind_vertex_data(std::uint32_t slot, const void *data, std::size_t size) {
  auto &s = device_->state_;
  if (slot >= s.vbos.size()) throw std::out_of_range("rhi: vertex slot out of range");
  const auto slice = device_->alloc_transient(data, size);
  s.vbos[slot] = {slice.buffer, slice.offset};
  s.vbos_dirty = true;
}

void CommandList::bind_uniform_data(std::uint32_t binding, const void *data, std::size_t size) {
  if (binding >= kMaxBindings) throw std::out_of_range("rhi: binding index exceeds kMaxBindings");
  const auto slice = device_->alloc_transient(data, size);
  auto &s = device_->state_;
  const Device::Bound b{.buffer = slice.buffer, .offset = slice.offset, .range = size};
  if (s.bound[binding] == b) return;
  s.bound[binding] = b;
  s.bindings_dirty = true;
}

void CommandList::draw(std::uint32_t vertices, std::uint32_t instances, std::uint32_t first_vertex,
                       std::uint32_t first_instance) {
  flush("draw", first_instance);
  auto &g = gles::gl();
  const auto mode = detail::to_gl(device_->state_.pipeline->desc_.topology);
  if (instances <= 1) g.DrawArrays(mode, static_cast<gles::GLint>(first_vertex), static_cast<gles::GLsizei>(vertices));
  else g.DrawArraysInstanced(mode, static_cast<gles::GLint>(first_vertex), static_cast<gles::GLsizei>(vertices),
                             static_cast<gles::GLsizei>(instances));
}

void CommandList::draw_indexed(std::uint32_t indices, std::uint32_t instances, std::uint32_t first_index,
                               std::int32_t vertex_offset, std::uint32_t first_instance) {
  flush("draw_indexed", first_instance);
  auto &g = gles::gl();
  auto &s = device_->state_;
  const auto mode = detail::to_gl(s.pipeline->desc_.topology);
  const gles::GLenum itype = s.index_type == IndexType::UInt16 ? gles::kUnsignedShort : gles::kUnsignedInt;
  const std::size_t isize = s.index_type == IndexType::UInt16 ? 2u : 4u;
  const auto *ptr = reinterpret_cast<const void *>(s.ibo_offset + static_cast<std::size_t>(first_index) * isize);
  if (instances <= 1) {
    if (vertex_offset == 0) g.DrawElements(mode, static_cast<gles::GLsizei>(indices), itype, ptr);
    else g.DrawElementsBaseVertex(mode, static_cast<gles::GLsizei>(indices), itype, ptr, vertex_offset);
  } else {
    if (vertex_offset == 0)
      g.DrawElementsInstanced(mode, static_cast<gles::GLsizei>(indices), itype, ptr, static_cast<gles::GLsizei>(instances));
    else
      g.DrawElementsInstancedBaseVertex(mode, static_cast<gles::GLsizei>(indices), itype, ptr,
                                        static_cast<gles::GLsizei>(instances), vertex_offset);
  }
}

void CommandList::flush(const char *what, std::uint32_t first_instance) {
  auto &s = device_->state_;
  if (!s.pipeline) throw std::logic_error(std::string("rhi::CommandList::") + what + " before bind_pipeline");
  auto &g = gles::gl();
  const auto &d = s.pipeline->desc_;

  if (s.pipeline_dirty) {
    g.UseProgram(s.pipeline->program_);
    g.BindVertexArray(s.pipeline->vao_);

    const auto &b = d.blend;
    if (b.enable) {
      g.Enable(gles::kBlend);
      g.BlendFuncSeparate(detail::to_gl(b.src_color), detail::to_gl(b.dst_color),
                          detail::to_gl(b.src_alpha), detail::to_gl(b.dst_alpha));
      g.BlendEquationSeparate(detail::to_gl(b.color_op), detail::to_gl(b.alpha_op));
    } else {
      g.Disable(gles::kBlend);
    }
    g.ColorMask(b.write_mask.has(ColorWrite::R) ? gles::kTrue : gles::kFalse,
                b.write_mask.has(ColorWrite::G) ? gles::kTrue : gles::kFalse,
                b.write_mask.has(ColorWrite::B) ? gles::kTrue : gles::kFalse,
                b.write_mask.has(ColorWrite::A) ? gles::kTrue : gles::kFalse);

    if (d.cull == CullMode::None) {
      g.Disable(gles::kCullFace);
    } else {
      g.Enable(gles::kCullFace);
      g.CullFace(d.cull == CullMode::Front ? gles::kFront : gles::kBack);
      g.FrontFace(d.front_face == FrontFace::CounterClockwise ? gles::kCw : gles::kCcw);
    }

    if (d.depth_test) {
      g.Enable(gles::kDepthTest);
      g.DepthFunc(detail::to_gl(d.depth_compare));
    } else {
      g.Disable(gles::kDepthTest);
    }
    g.DepthMask(d.depth_write ? gles::kTrue : gles::kFalse);

    if (d.primitive_restart) g.Enable(gles::kPrimitiveRestartFixedIndex);
    else g.Disable(gles::kPrimitiveRestartFixedIndex);

    s.pipeline_dirty = false;
  }

  if (s.pipeline->base_instance_loc_ >= 0) {
    g.Uniform1i(s.pipeline->base_instance_loc_, static_cast<gles::GLint>(first_instance));
  }

  if (s.vbos_dirty || first_instance != s.last_first_instance) {
    for (std::uint32_t slot = 0; slot < s.vbos.size(); ++slot) {
      if (!(s.pipeline->binding_mask_ & (1u << slot))) continue;
      const std::uint32_t stride = s.pipeline->binding_strides_[slot];
      std::size_t off = s.vbos[slot].offset;
      if (s.pipeline->binding_per_instance_[slot] && first_instance != 0)
        off += static_cast<std::size_t>(first_instance) * stride;
      g.BindVertexBuffer(slot, s.vbos[slot].buffer, static_cast<gles::GLintptr>(off),
                         static_cast<gles::GLsizei>(stride));
    }
    s.vbos_dirty = false;
    s.last_first_instance = first_instance;
  }

  if (s.ibo_dirty) {
    if (s.ibo) g.BindBuffer(gles::kElementArrayBuffer, s.ibo);
    s.ibo_dirty = false;
  }

  if (d.push_constant_size > 0 && s.push_dirty) {
    const std::size_t bytes = std::max<std::size_t>(s.push_end, d.push_constant_size);
    g.BindBuffer(gles::kUniformBuffer, device_->push_ubo_);
    g.BufferSubData(gles::kUniformBuffer, 0, static_cast<gles::GLsizeiptr>(bytes), s.push_data.data());
    g.BindBufferRange(gles::kUniformBuffer, kPushConstantBinding, device_->push_ubo_, 0,
                      static_cast<gles::GLsizeiptr>(kPushConstantCapacity));
    s.push_dirty = false;
  }

  if (s.bindings_dirty) {
    for (const auto &b : d.bindings) {
      const auto &bound = s.bound[b.binding];
      if (b.type == BindingType::Texture) {
        if (!bound.tex)
          throw std::logic_error("rhi(GLES32): '" + d.debug_name + "' binding " + std::to_string(b.binding) + " has no texture");
        g.ActiveTexture(gles::kTexture0 + b.binding);
        g.BindTexture(bound.target, bound.tex);
        g.BindSampler(b.binding, bound.sampler);
      } else {
        if (!bound.buffer)
          throw std::logic_error("rhi(GLES32): '" + d.debug_name + "' binding " + std::to_string(b.binding) + " has no buffer");
        const gles::GLenum target = b.type == BindingType::StorageBuffer ? gles::kShaderStorageBuffer : gles::kUniformBuffer;
        g.BindBufferRange(target, b.binding, bound.buffer, static_cast<gles::GLintptr>(bound.offset),
                          static_cast<gles::GLsizeiptr>(bound.range));
      }
    }
    s.bindings_dirty = false;
  }
}

void CommandList::upload(Texture &tex, const Buffer &staging, std::span<const TextureUpload> regions,
                         bool generate_mips) {
  if (device_->state_.pass) throw std::logic_error("rhi::CommandList::upload inside a render pass");
  if (regions.empty()) return;
  auto &g = gles::gl();
  const auto &d = tex.desc_;
  const auto fmt = detail::to_gl(d.format);
  const auto *base = static_cast<const std::byte *>(staging.mapped());
  if (!base) throw std::logic_error("rhi(GLES32): upload staging buffer must be host-mapped");

  g.ActiveTexture(gles::kTexture0 + 15);
  g.BindTexture(tex.target_, tex.tex_);
  g.PixelStorei(gles::kUnpackAlignment, 1);
  for (const auto &r : regions) {
    const std::uint32_t w = r.extent.width ? r.extent.width : std::max(1u, d.extent.width >> r.mip);
    const std::uint32_t h = r.extent.height ? r.extent.height : std::max(1u, d.extent.height >> r.mip);
    g.PixelStorei(gles::kUnpackRowLength, static_cast<gles::GLint>(r.row_pixels));
    const gles::GLenum face_target = d.cube ? (gles::kTextureCubeMapPositiveX + r.layer) : gles::kTexture2d;
    g.TexSubImage2D(face_target, static_cast<gles::GLint>(r.mip), r.offset.x, r.offset.y,
                    static_cast<gles::GLsizei>(w), static_cast<gles::GLsizei>(h), fmt.format, fmt.type,
                    base + r.buffer_offset);
  }
  g.PixelStorei(gles::kUnpackRowLength, 0);
  if (generate_mips && d.mip_levels > 1) g.GenerateMipmap(tex.target_);
  if (tex.alias_tex_) {
    const std::uint32_t layers = d.cube ? 6u : 1u;
    for (std::uint32_t mip = 0; mip < d.mip_levels; ++mip) {
      g.CopyImageSubData(tex.tex_, tex.target_, static_cast<gles::GLint>(mip), 0, 0, 0,
                         tex.alias_tex_, tex.target_, static_cast<gles::GLint>(mip), 0, 0, 0,
                         static_cast<gles::GLsizei>(std::max(1u, d.extent.width >> mip)),
                         static_cast<gles::GLsizei>(std::max(1u, d.extent.height >> mip)),
                         static_cast<gles::GLsizei>(layers));
    }
  }
}

void CommandList::upload(auroreengine::texture &tex, const Buffer &staging) {
  const TextureUpload whole{.extent = {static_cast<std::uint32_t>(tex.width), static_cast<std::uint32_t>(tex.height)}};
  upload(tex, staging, std::span<const TextureUpload>(&whole, 1));
}

void CommandList::upload(auroreengine::texture &tex, const Buffer &staging, std::span<const TextureUpload> regions) {
  if (device_->state_.pass) throw std::logic_error("rhi::CommandList::upload inside a render pass");
  if (regions.empty()) return;
  const gles::GLuint id = tex.ensure_gl_uploaded();
  if (!id) throw std::logic_error("rhi(GLES32): upload to unsized engine texture");
  const auto *base = static_cast<const std::byte *>(staging.mapped());
  if (!base) throw std::logic_error("rhi(GLES32): upload staging buffer must be host-mapped");
  auto &g = gles::gl();
  g.ActiveTexture(gles::kTexture0 + 15);
  g.BindTexture(gles::kTexture2d, id);
  g.PixelStorei(gles::kUnpackAlignment, 1);
  for (const auto &r : regions) {
    const std::uint32_t w = r.extent.width ? r.extent.width : static_cast<std::uint32_t>(tex.width);
    const std::uint32_t h = r.extent.height ? r.extent.height : static_cast<std::uint32_t>(tex.height);
    g.PixelStorei(gles::kUnpackRowLength, static_cast<gles::GLint>(r.row_pixels));
    g.TexSubImage2D(gles::kTexture2d, static_cast<gles::GLint>(r.mip), r.offset.x, r.offset.y,
                    static_cast<gles::GLsizei>(w), static_cast<gles::GLsizei>(h), gles::kRgba, gles::kUnsignedByte,
                    base + r.buffer_offset);
  }
  g.PixelStorei(gles::kUnpackRowLength, 0);
  tex.loaded.store(true, std::memory_order_release);
}

void CommandList::copy(const RenderTarget &source, auroreengine::texture &tex) {
  if (device_->state_.pass) throw std::logic_error("rhi::CommandList::copy inside a render pass");
  const auto &from = source.color_;
  if (!from || static_cast<int>(from.desc_.extent.width) != tex.width ||
      static_cast<int>(from.desc_.extent.height) != tex.height)
    throw std::invalid_argument("rhi::CommandList::copy needs a source the texture's size");
  const gles::GLuint dst_id = tex.ensure_gl_uploaded();
  auto &g = gles::gl();
  g.CopyImageSubData(from.tex_, gles::kTexture2d, 0, 0, 0, 0, dst_id, gles::kTexture2d, 0, 0, 0, 0,
                     static_cast<gles::GLsizei>(from.desc_.extent.width),
                     static_cast<gles::GLsizei>(from.desc_.extent.height), 1);
  tex.loaded.store(true, std::memory_order_release);
}

void CommandList::read_back(const Texture &tex, Buffer &destination) {
  if (device_->state_.pass) throw std::logic_error("rhi::CommandList::read_back inside a render pass");
  auto *dst = destination.mapped();
  if (!dst) throw std::logic_error("rhi(GLES32): read_back destination must be host-mapped");
  auto &g = gles::gl();
  const auto fmt = detail::to_gl(tex.desc_.format);
  g.BindFramebuffer(gles::kReadFramebuffer, device_->scratch_fbo_);
  g.FramebufferTexture2D(gles::kReadFramebuffer, gles::kColorAttachment0, gles::kTexture2d, tex.tex_, 0);
  g.ReadBuffer(gles::kColorAttachment0);
  g.PixelStorei(gles::kPackAlignment, 1);
  g.PixelStorei(gles::kPackRowLength, 0);
  g.ReadPixels(0, 0, static_cast<gles::GLsizei>(tex.desc_.extent.width),
               static_cast<gles::GLsizei>(tex.desc_.extent.height), fmt.format, fmt.type, dst);
  g.BindFramebuffer(gles::kReadFramebuffer, 0);
}

void CommandList::read_back(const auroreengine::texture &tex, Buffer &destination) {
  if (device_->state_.pass) throw std::logic_error("rhi::CommandList::read_back inside a render pass");
  if (!tex.loaded.load(std::memory_order_acquire)) throw std::logic_error("rhi::CommandList::read_back of an unloaded texture");
  auto *dst = destination.mapped();
  if (!dst) throw std::logic_error("rhi(GLES32): read_back destination must be host-mapped");
  const gles::GLuint id = tex.ensure_gl_uploaded();
  auto &g = gles::gl();
  g.BindFramebuffer(gles::kReadFramebuffer, device_->scratch_fbo_);
  g.FramebufferTexture2D(gles::kReadFramebuffer, gles::kColorAttachment0, gles::kTexture2d, id, 0);
  g.ReadBuffer(gles::kColorAttachment0);
  g.PixelStorei(gles::kPackAlignment, 1);
  g.PixelStorei(gles::kPackRowLength, 0);
  g.ReadPixels(0, 0, tex.width, tex.height, gles::kRgba, gles::kUnsignedByte, dst);
  g.BindFramebuffer(gles::kReadFramebuffer, 0);
}

export TextureRef texture_ref(const auroreengine::texture &t) {
  const gles::GLuint id = t.ensure_gl_uploaded();
  return TextureRef(id, gles::kTexture2d, t.pixel_format(),
                    Extent2D{static_cast<std::uint32_t>(t.width), static_cast<std::uint32_t>(t.height)});
}

#endif // AUROREENGINE_BACKEND_GLES32

} // namespace auroreengine::rhi
