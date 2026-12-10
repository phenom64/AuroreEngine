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
#include <utility>
#include <vector>

// Thin compile-time render hardware interface. Clients describe pipelines,
// targets and resources with :rhi.types and record through CommandList; the
// backend (Vulkan today, GLES 3.2 under AUROREENGINE_BACKEND_GLES32) owns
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

import vulkan_hpp;
import vma;

namespace auroreengine::rhi {

#if defined(AUROREENGINE_BACKEND_GLES32)
#error "The GLES 3.2 RHI backend is implemented in Pass 3; configure AUROREENGINE_BACKEND=VULKAN"
#endif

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

} // namespace auroreengine::rhi
