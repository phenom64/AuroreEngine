/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

// Backend-neutral value types of the Aurore render hardware interface. This
// partition must never import a graphics API: OpenXMB and other clients spell
// every format, state and flag through these types on all backends.
export module auroreengine:rhi.types;

export namespace auroreengine::rhi {

enum class Backend : std::uint8_t { Vulkan, GLES32 };

#if defined(AUROREENGINE_BACKEND_GLES32)
inline constexpr Backend kBackend = Backend::GLES32;
#else
inline constexpr Backend kBackend = Backend::Vulkan;
#endif

template <typename E>
  requires std::is_enum_v<E>
struct Flags {
  using Bits = std::underlying_type_t<E>;
  Bits bits{};
  constexpr Flags() = default;
  constexpr Flags(E e) : bits(static_cast<Bits>(e)) {}
  constexpr explicit Flags(Bits b) : bits(b) {}
  constexpr Flags operator|(Flags o) const { return Flags(Bits(bits | o.bits)); }
  constexpr Flags operator&(Flags o) const { return Flags(Bits(bits & o.bits)); }
  constexpr Flags &operator|=(Flags o) { bits |= o.bits; return *this; }
  constexpr bool has(E e) const { return (bits & static_cast<Bits>(e)) != 0; }
  constexpr explicit operator bool() const { return bits != 0; }
  constexpr bool operator==(const Flags &) const = default;
};

enum class PixelFormat : std::uint8_t {
  Undefined,
  RGBA8Unorm,
  RGBA8Srgb,
  BGRA8Unorm,
  BGRA8Srgb,
  R8Unorm,
  RG8Unorm,
  R16F,
  RG16F,
  RGBA16F,
  R32F,
  RGBA32F,
  D32F,
  D24S8,
};

constexpr bool is_depth(PixelFormat f) {
  return f == PixelFormat::D32F || f == PixelFormat::D24S8;
}
constexpr bool is_srgb(PixelFormat f) {
  return f == PixelFormat::RGBA8Srgb || f == PixelFormat::BGRA8Srgb;
}
constexpr std::uint32_t bytes_per_pixel(PixelFormat f) {
  switch (f) {
  case PixelFormat::R8Unorm: return 1;
  case PixelFormat::RG8Unorm:
  case PixelFormat::R16F: return 2;
  case PixelFormat::RGBA8Unorm:
  case PixelFormat::RGBA8Srgb:
  case PixelFormat::BGRA8Unorm:
  case PixelFormat::BGRA8Srgb:
  case PixelFormat::RG16F:
  case PixelFormat::R32F:
  case PixelFormat::D32F:
  case PixelFormat::D24S8: return 4;
  case PixelFormat::RGBA16F: return 8;
  case PixelFormat::RGBA32F: return 16;
  case PixelFormat::Undefined: return 0;
  }
  return 0;
}

enum class SampleCount : std::uint8_t { e1 = 1, e2 = 2, e4 = 4, e8 = 8 };

constexpr SampleCount sample_count_from_int(int n) {
  return n >= 8 ? SampleCount::e8 : n >= 4 ? SampleCount::e4 : n >= 2 ? SampleCount::e2 : SampleCount::e1;
}

enum class PresentMode : std::uint8_t { Immediate, Mailbox, Fifo, FifoRelaxed };

constexpr std::string_view to_string(PresentMode m) {
  switch (m) {
  case PresentMode::Immediate: return "Immediate";
  case PresentMode::Mailbox: return "Mailbox";
  case PresentMode::Fifo: return "Fifo";
  case PresentMode::FifoRelaxed: return "FifoRelaxed";
  }
  return "Fifo";
}

struct Extent2D {
  std::uint32_t width{};
  std::uint32_t height{};
  constexpr bool operator==(const Extent2D &) const = default;
};
struct Offset2D {
  std::int32_t x{};
  std::int32_t y{};
  constexpr bool operator==(const Offset2D &) const = default;
};
struct Rect2D {
  Offset2D offset{};
  Extent2D extent{};
  constexpr bool operator==(const Rect2D &) const = default;
};
struct Viewport {
  float x{}, y{}, width{}, height{};
  float min_depth{0.0F}, max_depth{1.0F};
  static constexpr Viewport full(Extent2D e) {
    return {0.0F, 0.0F, static_cast<float>(e.width), static_cast<float>(e.height), 0.0F, 1.0F};
  }
};

enum class BlendFactor : std::uint8_t {
  Zero, One,
  SrcColor, OneMinusSrcColor, DstColor, OneMinusDstColor,
  SrcAlpha, OneMinusSrcAlpha, DstAlpha, OneMinusDstAlpha,
  ConstantColor, OneMinusConstantColor,
};
enum class BlendOp : std::uint8_t { Add, Subtract, ReverseSubtract, Min, Max };

enum class ColorWrite : std::uint8_t { R = 1, G = 2, B = 4, A = 8 };
using ColorWriteMask = Flags<ColorWrite>;
inline constexpr ColorWriteMask kColorWriteAll{std::uint8_t{0xF}};

struct BlendState {
  bool enable{false};
  BlendFactor src_color{BlendFactor::One};
  BlendFactor dst_color{BlendFactor::Zero};
  BlendOp color_op{BlendOp::Add};
  BlendFactor src_alpha{BlendFactor::One};
  BlendFactor dst_alpha{BlendFactor::Zero};
  BlendOp alpha_op{BlendOp::Add};
  ColorWriteMask write_mask{kColorWriteAll};

  static constexpr BlendState opaque() { return {}; }
  static constexpr BlendState alpha() {
    return {true, BlendFactor::SrcAlpha, BlendFactor::OneMinusSrcAlpha, BlendOp::Add,
            BlendFactor::One, BlendFactor::OneMinusSrcAlpha, BlendOp::Add, kColorWriteAll};
  }
  static constexpr BlendState premultiplied_alpha() {
    return {true, BlendFactor::One, BlendFactor::OneMinusSrcAlpha, BlendOp::Add,
            BlendFactor::One, BlendFactor::OneMinusSrcAlpha, BlendOp::Add, kColorWriteAll};
  }
  static constexpr BlendState additive() {
    return {true, BlendFactor::One, BlendFactor::One, BlendOp::Add,
            BlendFactor::One, BlendFactor::One, BlendOp::Add, kColorWriteAll};
  }
};

enum class CullMode : std::uint8_t { None, Front, Back };
enum class FrontFace : std::uint8_t { CounterClockwise, Clockwise };
enum class CompareOp : std::uint8_t { Never, Less, Equal, LessOrEqual, Greater, NotEqual, GreaterOrEqual, Always };
enum class Topology : std::uint8_t { TriangleList, TriangleStrip, LineList, LineStrip, PointList };
enum class Filter : std::uint8_t { Nearest, Linear };
enum class MipmapMode : std::uint8_t { Nearest, Linear };
enum class AddressMode : std::uint8_t { Repeat, MirroredRepeat, ClampToEdge, ClampToBorder };
enum class IndexType : std::uint8_t { UInt16, UInt32 };

enum class LoadOp : std::uint8_t { Load, Clear, DontCare };
enum class StoreOp : std::uint8_t { Store, DontCare };

enum class BufferUsage : std::uint8_t {
  Vertex = 1, Index = 2, Uniform = 4, Storage = 8, TransferSrc = 16, TransferDst = 32,
};
using BufferUsageFlags = Flags<BufferUsage>;

enum class MemoryHint : std::uint8_t {
  GpuOnly,        // device-local; filled through staging copies
  CpuToGpuMapped, // host-visible, persistently mapped (dynamic UBO/VBO)
  GpuToCpu,       // readback
};

enum class TextureUsage : std::uint8_t {
  Sampled = 1, ColorAttachment = 2, DepthAttachment = 4,
  TransferSrc = 8, TransferDst = 16, TransientMsaa = 32, Storage = 64,
};
using TextureUsageFlags = Flags<TextureUsage>;

// Channel routing applied when a texture is sampled.
enum class Swizzle : std::uint8_t {
  Identity,
  RRR1, // single-channel data sampled as opaque grey (luminance)
  RRRR, // single-channel data replicated into alpha (coverage masks)
};

// One staging-buffer region copied into a texture subresource.
struct TextureUpload {
  std::size_t buffer_offset{0};
  std::uint32_t layer{0};     // cube face or array layer
  std::uint32_t mip{0};
  Offset2D offset{};
  Extent2D extent{};          // {0,0}: the whole mip level
  std::uint32_t row_pixels{0}; // staging row length in texels; 0 = tightly packed
};

enum class ShaderStage : std::uint8_t { Vertex = 1, Fragment = 2, Compute = 4 };
using ShaderStageFlags = Flags<ShaderStage>;
inline constexpr ShaderStageFlags kGraphicsStages{std::uint8_t{3}};

enum class BindingType : std::uint8_t { UniformBuffer, StorageBuffer, Texture };

struct BindingDesc {
  std::uint32_t binding{};
  BindingType type{BindingType::Texture};
  ShaderStageFlags stages{kGraphicsStages};
};

enum class VertexFormat : std::uint8_t {
  Float, Float2, Float3, Float4,
  UByte4Norm, UShort2Norm, UInt, UInt2, Int, Int2,
};
constexpr std::uint32_t vertex_format_size(VertexFormat f) {
  switch (f) {
  case VertexFormat::Float: case VertexFormat::UInt: case VertexFormat::Int:
  case VertexFormat::UByte4Norm: case VertexFormat::UShort2Norm: return 4;
  case VertexFormat::Float2: case VertexFormat::UInt2: case VertexFormat::Int2: return 8;
  case VertexFormat::Float3: return 12;
  case VertexFormat::Float4: return 16;
  }
  return 0;
}

struct VertexAttribute {
  std::uint32_t location{};
  std::uint32_t binding{};
  VertexFormat format{VertexFormat::Float};
  std::uint32_t offset{};
};
struct VertexBinding {
  std::uint32_t binding{};
  std::uint32_t stride{};
  bool per_instance{false};
};

struct SamplerDesc {
  Filter mag_filter{Filter::Linear};
  Filter min_filter{Filter::Linear};
  MipmapMode mipmap_mode{MipmapMode::Linear};
  AddressMode address_u{AddressMode::ClampToEdge};
  AddressMode address_v{AddressMode::ClampToEdge};
  AddressMode address_w{AddressMode::ClampToEdge};
  float max_anisotropy{0.0F}; // 0 disables anisotropy
  float min_lod{0.0F};
  float max_lod{1000.0F};
  constexpr bool operator==(const SamplerDesc &) const = default;

  static constexpr SamplerDesc linear_clamp() { return {}; }
  static constexpr SamplerDesc nearest_clamp() {
    return {Filter::Nearest, Filter::Nearest, MipmapMode::Nearest};
  }
  static constexpr SamplerDesc linear_repeat() {
    return {Filter::Linear, Filter::Linear, MipmapMode::Linear,
            AddressMode::Repeat, AddressMode::Repeat, AddressMode::Repeat};
  }
};

union ClearColor {
  std::array<float, 4> f32;
  std::array<std::uint32_t, 4> u32;
};

struct ClearValue {
  bool depth{false};
  ClearColor color{.f32 = {0.0F, 0.0F, 0.0F, 0.0F}};
  float depth_value{1.0F};
  std::uint32_t stencil_value{0};

  static constexpr ClearValue rgba(float r, float g, float b, float a) {
    ClearValue v{};
    v.color.f32 = {r, g, b, a};
    return v;
  }
  static constexpr ClearValue depth_stencil(float d = 1.0F, std::uint32_t s = 0) {
    ClearValue v{};
    v.depth = true;
    v.depth_value = d;
    v.stencil_value = s;
    return v;
  }
};

// Shader code for one stage. On Vulkan `spirv` is populated; on GLES32 `glsl`
// carries the `#version 320 es` translation produced at build time from the
// same SPIR-V by SPIRV-Cross. Both come from one #embed of `<shader>.blob`.
struct ShaderBlob {
  std::span<const std::uint32_t> spirv{};
  std::string_view glsl{};
  const char *entry{"main"};
};

namespace detail {
#if defined(AUROREENGINE_BACKEND_GLES32)
template <std::array Bytes>
  requires(sizeof(typename decltype(Bytes)::value_type) == 1)
inline constexpr auto kGlslShaderChars = []() consteval {
  std::array<char, Bytes.size() + 1> out{};
  for (std::size_t i = 0; i < Bytes.size(); ++i)
    out[i] = static_cast<char>(Bytes[i]);
  out[Bytes.size()] = '\0';
  return out;
}();
#else
template <std::array Bytes>
  requires(sizeof(typename decltype(Bytes)::value_type) == 1)
inline constexpr auto kSpirvShaderWords = []() consteval {
  static_assert(Bytes.size() % sizeof(std::uint32_t) == 0,
                "SPIR-V shader blob size must be a multiple of 4 bytes");
  return std::bit_cast<std::array<std::uint32_t, Bytes.size() / sizeof(std::uint32_t)>>(Bytes);
}();
#endif
} // namespace detail

template <std::array Bytes>
  requires(sizeof(typename decltype(Bytes)::value_type) == 1)
constexpr ShaderBlob shader(const char *entry = "main") noexcept {
#if defined(AUROREENGINE_BACKEND_GLES32)
  const auto &chars = detail::kGlslShaderChars<Bytes>;
  return {.glsl = std::string_view(chars.data(), Bytes.size()), .entry = entry};
#else
  return {.spirv = detail::kSpirvShaderWords<Bytes>, .entry = entry};
#endif
}

} // namespace auroreengine::rhi
