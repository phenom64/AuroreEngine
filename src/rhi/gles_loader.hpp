/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#if defined(_WIN32)
#define AURORE_GL_APIENTRY __stdcall
#else
#define AURORE_GL_APIENTRY
#endif

namespace auroreengine::gles {

using GLenum = std::uint32_t;
using GLboolean = std::uint8_t;
using GLbitfield = std::uint32_t;
using GLbyte = std::int8_t;
using GLshort = std::int16_t;
using GLint = std::int32_t;
using GLsizei = std::int32_t;
using GLubyte = std::uint8_t;
using GLushort = std::uint16_t;
using GLuint = std::uint32_t;
using GLfloat = float;
using GLchar = char;
using GLsizeiptr = std::ptrdiff_t;
using GLintptr = std::ptrdiff_t;
using GLint64 = std::int64_t;
using GLuint64 = std::uint64_t;
using GLDEBUGPROC = void(AURORE_GL_APIENTRY *)(GLenum source, GLenum type, GLuint id, GLenum severity,
                                               GLsizei length, const GLchar *message, const void *userParam);

inline constexpr GLboolean kFalse = 0;
inline constexpr GLboolean kTrue = 1;

// Errors
inline constexpr GLenum kNoError = 0x0000;

// Clear bits
inline constexpr GLbitfield kDepthBufferBit = 0x00000100;
inline constexpr GLbitfield kStencilBufferBit = 0x00000400;
inline constexpr GLbitfield kColorBufferBit = 0x00004000;

// Primitives
inline constexpr GLenum kPoints = 0x0000;
inline constexpr GLenum kLines = 0x0001;
inline constexpr GLenum kLineStrip = 0x0003;
inline constexpr GLenum kTriangles = 0x0004;
inline constexpr GLenum kTriangleStrip = 0x0005;

// Blend factors
inline constexpr GLenum kZero = 0;
inline constexpr GLenum kOne = 1;
inline constexpr GLenum kSrcColor = 0x0300;
inline constexpr GLenum kOneMinusSrcColor = 0x0301;
inline constexpr GLenum kSrcAlpha = 0x0302;
inline constexpr GLenum kOneMinusSrcAlpha = 0x0303;
inline constexpr GLenum kDstAlpha = 0x0304;
inline constexpr GLenum kOneMinusDstAlpha = 0x0305;
inline constexpr GLenum kDstColor = 0x0306;
inline constexpr GLenum kOneMinusDstColor = 0x0307;
inline constexpr GLenum kConstantColor = 0x8001;
inline constexpr GLenum kOneMinusConstantColor = 0x8002;

// Blend equations
inline constexpr GLenum kFuncAdd = 0x8006;
inline constexpr GLenum kMin = 0x8007;
inline constexpr GLenum kMax = 0x8008;
inline constexpr GLenum kFuncSubtract = 0x800A;
inline constexpr GLenum kFuncReverseSubtract = 0x800B;

// Compare ops
inline constexpr GLenum kNever = 0x0200;
inline constexpr GLenum kLess = 0x0201;
inline constexpr GLenum kEqual = 0x0202;
inline constexpr GLenum kLequal = 0x0203;
inline constexpr GLenum kGreater = 0x0204;
inline constexpr GLenum kNotequal = 0x0205;
inline constexpr GLenum kGequal = 0x0206;
inline constexpr GLenum kAlways = 0x0207;

// Cull & front face
inline constexpr GLenum kFront = 0x0404;
inline constexpr GLenum kBack = 0x0405;
inline constexpr GLenum kCw = 0x0900;
inline constexpr GLenum kCcw = 0x0901;

// Enable caps
inline constexpr GLenum kCullFace = 0x0B44;
inline constexpr GLenum kDepthTest = 0x0B71;
inline constexpr GLenum kBlend = 0x0BE2;
inline constexpr GLenum kScissorTest = 0x0C11;
inline constexpr GLenum kPrimitiveRestartFixedIndex = 0x8D69;
inline constexpr GLenum kDebugOutput = 0x92E0;
inline constexpr GLenum kDebugOutputSynchronous = 0x8242;

// Pixel store
inline constexpr GLenum kUnpackRowLength = 0x0CF2;
inline constexpr GLenum kUnpackAlignment = 0x0CF5;
inline constexpr GLenum kPackRowLength = 0x0D02;
inline constexpr GLenum kPackAlignment = 0x0D05;

// Types
inline constexpr GLenum kByte = 0x1400;
inline constexpr GLenum kUnsignedByte = 0x1401;
inline constexpr GLenum kShort = 0x1402;
inline constexpr GLenum kUnsignedShort = 0x1403;
inline constexpr GLenum kInt = 0x1404;
inline constexpr GLenum kUnsignedInt = 0x1405;
inline constexpr GLenum kFloat = 0x1406;
inline constexpr GLenum kHalfFloat = 0x140B;

// Queries & strings
inline constexpr GLenum kVendor = 0x1F00;
inline constexpr GLenum kRenderer = 0x1F01;
inline constexpr GLenum kVersion = 0x1F02;
inline constexpr GLenum kExtensions = 0x1F03;
inline constexpr GLenum kNumExtensions = 0x821D;
inline constexpr GLenum kMaxTextureSize = 0x0D33;
inline constexpr GLenum kMaxSamples = 0x8D57;
inline constexpr GLenum kUniformBufferOffsetAlignment = 0x8A34;
inline constexpr GLenum kMaxUniformBufferBindings = 0x8A2F;
inline constexpr GLenum kMaxTextureMaxAnisotropyExt = 0x84FF;
inline constexpr GLenum kTextureMaxAnisotropyExt = 0x84FE;

// Pixel formats & sized internal formats
inline constexpr GLenum kRed = 0x1903;
inline constexpr GLenum kRg = 0x8227;
inline constexpr GLenum kRgba = 0x1908;
inline constexpr GLenum kDepthComponent = 0x1902;
inline constexpr GLenum kDepthStencil = 0x84F9;

inline constexpr GLenum kR8 = 0x8229;
inline constexpr GLenum kRg8 = 0x822B;
inline constexpr GLenum kRgba8 = 0x8058;
inline constexpr GLenum kSrgb8Alpha8 = 0x8C43;
inline constexpr GLenum kR16f = 0x822D;
inline constexpr GLenum kRg16f = 0x822F;
inline constexpr GLenum kRgba16f = 0x881A;
inline constexpr GLenum kR32f = 0x822E;
inline constexpr GLenum kRgba32f = 0x8814;
inline constexpr GLenum kDepthComponent32f = 0x8CAC;
inline constexpr GLenum kDepth24Stencil8 = 0x88F0;

// Texture targets & units & parameters
inline constexpr GLenum kTexture0 = 0x84C0;
inline constexpr GLenum kTexture2d = 0x0DE1;
inline constexpr GLenum kTextureCubeMap = 0x8513;
inline constexpr GLenum kTextureCubeMapPositiveX = 0x8515;

inline constexpr GLenum kNearest = 0x2600;
inline constexpr GLenum kLinear = 0x2601;
inline constexpr GLenum kNearestMipmapNearest = 0x2700;
inline constexpr GLenum kLinearMipmapNearest = 0x2701;
inline constexpr GLenum kNearestMipmapLinear = 0x2702;
inline constexpr GLenum kLinearMipmapLinear = 0x2703;

inline constexpr GLenum kTextureMagFilter = 0x2800;
inline constexpr GLenum kTextureMinFilter = 0x2801;
inline constexpr GLenum kTextureWrapS = 0x2802;
inline constexpr GLenum kTextureWrapT = 0x2803;
inline constexpr GLenum kTextureWrapR = 0x8072;
inline constexpr GLenum kTextureMinLod = 0x813A;
inline constexpr GLenum kTextureMaxLod = 0x813B;
inline constexpr GLenum kTextureSwizzleR = 0x8E42;
inline constexpr GLenum kTextureSwizzleG = 0x8E43;
inline constexpr GLenum kTextureSwizzleB = 0x8E44;
inline constexpr GLenum kTextureSwizzleA = 0x8E45;

inline constexpr GLenum kRepeat = 0x2901;
inline constexpr GLenum kClampToEdge = 0x812F;
inline constexpr GLenum kMirroredRepeat = 0x8370;
inline constexpr GLenum kClampToBorder = 0x812D;

// Buffers
inline constexpr GLenum kArrayBuffer = 0x8892;
inline constexpr GLenum kElementArrayBuffer = 0x8893;
inline constexpr GLenum kUniformBuffer = 0x8A11;
inline constexpr GLenum kShaderStorageBuffer = 0x90D2;
inline constexpr GLenum kCopyReadBuffer = 0x8F36;
inline constexpr GLenum kCopyWriteBuffer = 0x8F37;

inline constexpr GLenum kStaticDraw = 0x88E4;
inline constexpr GLenum kDynamicDraw = 0x88E8;
inline constexpr GLenum kStreamDraw = 0x88E0;

inline constexpr GLbitfield kMapReadBit = 0x0001;
inline constexpr GLbitfield kMapWriteBit = 0x0002;
inline constexpr GLbitfield kMapInvalidateRangeBit = 0x0004;
inline constexpr GLbitfield kMapInvalidateBufferBit = 0x0008;

// Framebuffers & renderbuffers
inline constexpr GLenum kFramebuffer = 0x8D40;
inline constexpr GLenum kReadFramebuffer = 0x8CA8;
inline constexpr GLenum kDrawFramebuffer = 0x8CA9;
inline constexpr GLenum kRenderbuffer = 0x8D41;
inline constexpr GLenum kColorAttachment0 = 0x8CE0;
inline constexpr GLenum kDepthAttachment = 0x8D00;
inline constexpr GLenum kDepthStencilAttachment = 0x821A;
inline constexpr GLenum kFramebufferComplete = 0x8CD5;
inline constexpr GLenum kBackColor = 0x0405;
inline constexpr GLenum kColor = 0x1800;
inline constexpr GLenum kDepth = 0x1801;
inline constexpr GLenum kStencil = 0x1802;

// Shaders & programs
inline constexpr GLenum kFragmentShader = 0x8B30;
inline constexpr GLenum kVertexShader = 0x8B31;
inline constexpr GLenum kCompileStatus = 0x8B81;
inline constexpr GLenum kLinkStatus = 0x8B82;
inline constexpr GLenum kInfoLogLength = 0x8B84;
inline constexpr GLuint kInvalidIndex = 0xFFFFFFFFu;

// Debug labels & severity
inline constexpr GLenum kObjectBuffer = 0x82E0;
inline constexpr GLenum kObjectShader = 0x82E1;
inline constexpr GLenum kObjectProgram = 0x82E2;
inline constexpr GLenum kObjectTexture = 0x1702;
inline constexpr GLenum kObjectFramebuffer = 0x8D40;
inline constexpr GLenum kDebugSeverityHigh = 0x9146;
inline constexpr GLenum kDebugSeverityMedium = 0x9147;
inline constexpr GLenum kDebugSeverityLow = 0x9148;
inline constexpr GLenum kDebugSeverityNotification = 0x826B;

// Memory barriers
inline constexpr GLbitfield kAllBarrierBits = 0xFFFFFFFFu;

struct Capabilities {
  std::string vendor;
  std::string renderer;
  std::string version;
  bool multisampled_render_to_texture{false};
  bool texture_view{false};
  bool color_buffer_float{false};
  bool color_buffer_half_float{false};
  bool float_blend{false};
  bool texture_filter_anisotropic{false};
  float max_anisotropy{1.0F};
  int max_samples{1};
  int max_texture_size{2048};
  int ubo_offset_alignment{256};
  int max_ubo_bindings{24};
};

struct Dispatch {
  GLenum(AURORE_GL_APIENTRY *GetError)(){};
  const GLubyte *(AURORE_GL_APIENTRY *GetString)(GLenum){};
  const GLubyte *(AURORE_GL_APIENTRY *GetStringi)(GLenum, GLuint){};
  void(AURORE_GL_APIENTRY *GetIntegerv)(GLenum, GLint *){};
  void(AURORE_GL_APIENTRY *GetFloatv)(GLenum, GLfloat *){};

  void(AURORE_GL_APIENTRY *Enable)(GLenum){};
  void(AURORE_GL_APIENTRY *Disable)(GLenum){};
  void(AURORE_GL_APIENTRY *Viewport)(GLint, GLint, GLsizei, GLsizei){};
  void(AURORE_GL_APIENTRY *Scissor)(GLint, GLint, GLsizei, GLsizei){};
  void(AURORE_GL_APIENTRY *ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat){};
  void(AURORE_GL_APIENTRY *ClearDepthf)(GLfloat){};
  void(AURORE_GL_APIENTRY *ClearStencil)(GLint){};
  void(AURORE_GL_APIENTRY *Clear)(GLbitfield){};
  void(AURORE_GL_APIENTRY *ColorMask)(GLboolean, GLboolean, GLboolean, GLboolean){};
  void(AURORE_GL_APIENTRY *BlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum){};
  void(AURORE_GL_APIENTRY *BlendEquationSeparate)(GLenum, GLenum){};
  void(AURORE_GL_APIENTRY *CullFace)(GLenum){};
  void(AURORE_GL_APIENTRY *FrontFace)(GLenum){};
  void(AURORE_GL_APIENTRY *DepthFunc)(GLenum){};
  void(AURORE_GL_APIENTRY *DepthMask)(GLboolean){};
  void(AURORE_GL_APIENTRY *PixelStorei)(GLenum, GLint){};
  void(AURORE_GL_APIENTRY *Flush)(){};
  void(AURORE_GL_APIENTRY *Finish)(){};
  void(AURORE_GL_APIENTRY *MemoryBarrier)(GLbitfield){};

  void(AURORE_GL_APIENTRY *GenBuffers)(GLsizei, GLuint *){};
  void(AURORE_GL_APIENTRY *DeleteBuffers)(GLsizei, const GLuint *){};
  void(AURORE_GL_APIENTRY *BindBuffer)(GLenum, GLuint){};
  void(AURORE_GL_APIENTRY *BindBufferRange)(GLenum, GLuint, GLuint, GLintptr, GLsizeiptr){};
  void(AURORE_GL_APIENTRY *BufferData)(GLenum, GLsizeiptr, const void *, GLenum){};
  void(AURORE_GL_APIENTRY *BufferSubData)(GLenum, GLintptr, GLsizeiptr, const void *){};
  void *(AURORE_GL_APIENTRY *MapBufferRange)(GLenum, GLintptr, GLsizeiptr, GLbitfield){};
  GLboolean(AURORE_GL_APIENTRY *UnmapBuffer)(GLenum){};

  void(AURORE_GL_APIENTRY *GenVertexArrays)(GLsizei, GLuint *){};
  void(AURORE_GL_APIENTRY *DeleteVertexArrays)(GLsizei, const GLuint *){};
  void(AURORE_GL_APIENTRY *BindVertexArray)(GLuint){};
  void(AURORE_GL_APIENTRY *EnableVertexAttribArray)(GLuint){};
  void(AURORE_GL_APIENTRY *DisableVertexAttribArray)(GLuint){};
  void(AURORE_GL_APIENTRY *VertexAttribFormat)(GLuint, GLint, GLenum, GLboolean, GLuint){};
  void(AURORE_GL_APIENTRY *VertexAttribIFormat)(GLuint, GLint, GLenum, GLuint){};
  void(AURORE_GL_APIENTRY *VertexAttribBinding)(GLuint, GLuint){};
  void(AURORE_GL_APIENTRY *VertexBindingDivisor)(GLuint, GLuint){};
  void(AURORE_GL_APIENTRY *BindVertexBuffer)(GLuint, GLuint, GLintptr, GLsizei){};

  void(AURORE_GL_APIENTRY *GenTextures)(GLsizei, GLuint *){};
  void(AURORE_GL_APIENTRY *DeleteTextures)(GLsizei, const GLuint *){};
  void(AURORE_GL_APIENTRY *ActiveTexture)(GLenum){};
  void(AURORE_GL_APIENTRY *BindTexture)(GLenum, GLuint){};
  void(AURORE_GL_APIENTRY *TexStorage2D)(GLenum, GLsizei, GLenum, GLsizei, GLsizei){};
  void(AURORE_GL_APIENTRY *TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *){};
  void(AURORE_GL_APIENTRY *TexParameteri)(GLenum, GLenum, GLint){};
  void(AURORE_GL_APIENTRY *TexParameterf)(GLenum, GLenum, GLfloat){};
  void(AURORE_GL_APIENTRY *GenerateMipmap)(GLenum){};
  void(AURORE_GL_APIENTRY *CopyImageSubData)(GLuint, GLenum, GLint, GLint, GLint, GLint,
                                             GLuint, GLenum, GLint, GLint, GLint, GLint,
                                             GLsizei, GLsizei, GLsizei){};

  void(AURORE_GL_APIENTRY *GenSamplers)(GLsizei, GLuint *){};
  void(AURORE_GL_APIENTRY *DeleteSamplers)(GLsizei, const GLuint *){};
  void(AURORE_GL_APIENTRY *BindSampler)(GLuint, GLuint){};
  void(AURORE_GL_APIENTRY *SamplerParameteri)(GLuint, GLenum, GLint){};
  void(AURORE_GL_APIENTRY *SamplerParameterf)(GLuint, GLenum, GLfloat){};

  void(AURORE_GL_APIENTRY *GenFramebuffers)(GLsizei, GLuint *){};
  void(AURORE_GL_APIENTRY *DeleteFramebuffers)(GLsizei, const GLuint *){};
  void(AURORE_GL_APIENTRY *BindFramebuffer)(GLenum, GLuint){};
  GLenum(AURORE_GL_APIENTRY *CheckFramebufferStatus)(GLenum){};
  void(AURORE_GL_APIENTRY *FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint){};
  void(AURORE_GL_APIENTRY *FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint){};
  void(AURORE_GL_APIENTRY *DrawBuffers)(GLsizei, const GLenum *){};
  void(AURORE_GL_APIENTRY *ReadBuffer)(GLenum){};
  void(AURORE_GL_APIENTRY *BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint,
                                            GLbitfield, GLenum){};
  void(AURORE_GL_APIENTRY *InvalidateFramebuffer)(GLenum, GLsizei, const GLenum *){};
  void(AURORE_GL_APIENTRY *ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *){};

  void(AURORE_GL_APIENTRY *GenRenderbuffers)(GLsizei, GLuint *){};
  void(AURORE_GL_APIENTRY *DeleteRenderbuffers)(GLsizei, const GLuint *){};
  void(AURORE_GL_APIENTRY *BindRenderbuffer)(GLenum, GLuint){};
  void(AURORE_GL_APIENTRY *RenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei){};
  void(AURORE_GL_APIENTRY *RenderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei){};

  GLuint(AURORE_GL_APIENTRY *CreateShader)(GLenum){};
  void(AURORE_GL_APIENTRY *DeleteShader)(GLuint){};
  void(AURORE_GL_APIENTRY *ShaderSource)(GLuint, GLsizei, const GLchar *const *, const GLint *){};
  void(AURORE_GL_APIENTRY *CompileShader)(GLuint){};
  void(AURORE_GL_APIENTRY *GetShaderiv)(GLuint, GLenum, GLint *){};
  void(AURORE_GL_APIENTRY *GetShaderInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *){};

  GLuint(AURORE_GL_APIENTRY *CreateProgram)(){};
  void(AURORE_GL_APIENTRY *DeleteProgram)(GLuint){};
  void(AURORE_GL_APIENTRY *AttachShader)(GLuint, GLuint){};
  void(AURORE_GL_APIENTRY *DetachShader)(GLuint, GLuint){};
  void(AURORE_GL_APIENTRY *LinkProgram)(GLuint){};
  void(AURORE_GL_APIENTRY *UseProgram)(GLuint){};
  void(AURORE_GL_APIENTRY *GetProgramiv)(GLuint, GLenum, GLint *){};
  void(AURORE_GL_APIENTRY *GetProgramInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *){};
  GLuint(AURORE_GL_APIENTRY *GetUniformBlockIndex)(GLuint, const GLchar *){};
  void(AURORE_GL_APIENTRY *UniformBlockBinding)(GLuint, GLuint, GLuint){};
  GLint(AURORE_GL_APIENTRY *GetUniformLocation)(GLuint, const GLchar *){};
  void(AURORE_GL_APIENTRY *Uniform1i)(GLint, GLint){};

  void(AURORE_GL_APIENTRY *DrawArrays)(GLenum, GLint, GLsizei){};
  void(AURORE_GL_APIENTRY *DrawArraysInstanced)(GLenum, GLint, GLsizei, GLsizei){};
  void(AURORE_GL_APIENTRY *DrawElements)(GLenum, GLsizei, GLenum, const void *){};
  void(AURORE_GL_APIENTRY *DrawElementsBaseVertex)(GLenum, GLsizei, GLenum, const void *, GLint){};
  void(AURORE_GL_APIENTRY *DrawElementsInstanced)(GLenum, GLsizei, GLenum, const void *, GLsizei){};
  void(AURORE_GL_APIENTRY *DrawElementsInstancedBaseVertex)(GLenum, GLsizei, GLenum, const void *, GLsizei, GLint){};

  void(AURORE_GL_APIENTRY *DebugMessageCallback)(GLDEBUGPROC, const void *){};
  void(AURORE_GL_APIENTRY *ObjectLabel)(GLenum, GLuint, GLsizei, const GLchar *){};

  // Optional extensions
  void(AURORE_GL_APIENTRY *FramebufferTexture2DMultisampleEXT)(GLenum, GLenum, GLenum, GLuint, GLint, GLsizei){};
  void(AURORE_GL_APIENTRY *RenderbufferStorageMultisampleEXT)(GLenum, GLsizei, GLenum, GLsizei, GLsizei){};
  void(AURORE_GL_APIENTRY *TextureViewOES)(GLuint, GLenum, GLuint, GLenum, GLuint, GLuint, GLuint, GLuint){};
};

using GetProcFn = void *(*)(const char *);

Dispatch &gl() noexcept;
const Capabilities &caps() noexcept;
bool load(GetProcFn get_proc);
void set_object_label(GLenum type, GLuint id, const std::string &name) noexcept;

// Thread-safe deferred texture deletion for textures destroyed off the GL thread.
void defer_delete_texture(GLuint tex) noexcept;
void drain_deferred_deletes() noexcept;

// Optional headless surfaceless EGL context (Linux/Mesa/embedded) so headless
// rendering and probe_graphics_devices() work without X11 or Wayland.
class HeadlessEglContext {
public:
  HeadlessEglContext() = default;
  HeadlessEglContext(const HeadlessEglContext &) = delete;
  HeadlessEglContext &operator=(const HeadlessEglContext &) = delete;
  HeadlessEglContext(HeadlessEglContext &&other) noexcept;
  HeadlessEglContext &operator=(HeadlessEglContext &&other) noexcept;
  ~HeadlessEglContext();

  bool create();
  void destroy() noexcept;
  [[nodiscard]] bool valid() const noexcept { return context_ != nullptr; }
  [[nodiscard]] static void *get_proc_address(const char *name) noexcept;

private:
  void *lib_egl_{nullptr};
  void *lib_gles_{nullptr};
  void *display_{nullptr};
  void *surface_{nullptr};
  void *context_{nullptr};
};

} // namespace auroreengine::gles
