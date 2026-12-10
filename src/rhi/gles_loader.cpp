/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
#include "gles_loader.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <dlfcn.h>
#endif

namespace auroreengine::gles {

namespace {
Dispatch g_dispatch{};
Capabilities g_caps{};
std::mutex g_delete_mutex;
std::vector<GLuint> g_deferred_textures;

template <typename Fn>
bool load_fn(GetProcFn get_proc, Fn &out, const char *name) {
  out = reinterpret_cast<Fn>(get_proc(name));
  return out != nullptr;
}

#if defined(__unix__) && !defined(__APPLE__)
using EGLDisplay = void *;
using EGLConfig = void *;
using EGLContext = void *;
using EGLSurface = void *;
using EGLBoolean = unsigned int;
using EGLint = int;
using EGLenum = unsigned int;

inline constexpr EGLenum kEglPlatformSurfacelessMesa = 0x31DD;
inline constexpr EGLenum kEglOpenglEsApi = 0x30A0;
inline constexpr EGLint kEglOpenglEs3Bit = 0x0040;
inline constexpr EGLint kEglSurfaceType = 0x3033;
inline constexpr EGLint kEglPbufferBit = 0x0001;
inline constexpr EGLint kEglRenderableType = 0x3040;
inline constexpr EGLint kEglRedSize = 0x3024;
inline constexpr EGLint kEglGreenSize = 0x3023;
inline constexpr EGLint kEglBlueSize = 0x3022;
inline constexpr EGLint kEglAlphaSize = 0x3021;
inline constexpr EGLint kEglWidth = 0x3057;
inline constexpr EGLint kEglHeight = 0x3056;
inline constexpr EGLint kEglContextMajorVersion = 0x3098;
inline constexpr EGLint kEglContextMinorVersion = 0x30FB;
inline constexpr EGLint kEglNone = 0x3038;

void *g_active_egl_lib = nullptr;
void *g_active_gles_lib = nullptr;
#endif
} // namespace

Dispatch &gl() noexcept { return g_dispatch; }
const Capabilities &caps() noexcept { return g_caps; }

bool load(GetProcFn get_proc) {
  if (!get_proc) return false;
  Dispatch d{};
  bool ok = true;
#define REQ(name) ok = load_fn(get_proc, d.name, "gl" #name) && ok
  REQ(GetError);
  REQ(GetString);
  REQ(GetStringi);
  REQ(GetIntegerv);
  REQ(GetFloatv);
  REQ(Enable);
  REQ(Disable);
  REQ(Viewport);
  REQ(Scissor);
  REQ(ClearColor);
  REQ(ClearDepthf);
  REQ(ClearStencil);
  REQ(Clear);
  REQ(ColorMask);
  REQ(BlendFuncSeparate);
  REQ(BlendEquationSeparate);
  REQ(CullFace);
  REQ(FrontFace);
  REQ(DepthFunc);
  REQ(DepthMask);
  REQ(PixelStorei);
  REQ(Flush);
  REQ(Finish);
  REQ(MemoryBarrier);
  REQ(GenBuffers);
  REQ(DeleteBuffers);
  REQ(BindBuffer);
  REQ(BindBufferRange);
  REQ(BufferData);
  REQ(BufferSubData);
  REQ(MapBufferRange);
  REQ(UnmapBuffer);
  REQ(GenVertexArrays);
  REQ(DeleteVertexArrays);
  REQ(BindVertexArray);
  REQ(EnableVertexAttribArray);
  REQ(DisableVertexAttribArray);
  REQ(VertexAttribFormat);
  REQ(VertexAttribIFormat);
  REQ(VertexAttribBinding);
  REQ(VertexBindingDivisor);
  REQ(BindVertexBuffer);
  REQ(GenTextures);
  REQ(DeleteTextures);
  REQ(ActiveTexture);
  REQ(BindTexture);
  REQ(TexStorage2D);
  REQ(TexSubImage2D);
  REQ(TexParameteri);
  REQ(TexParameterf);
  REQ(GenerateMipmap);
  REQ(CopyImageSubData);
  REQ(GenSamplers);
  REQ(DeleteSamplers);
  REQ(BindSampler);
  REQ(SamplerParameteri);
  REQ(SamplerParameterf);
  REQ(GenFramebuffers);
  REQ(DeleteFramebuffers);
  REQ(BindFramebuffer);
  REQ(CheckFramebufferStatus);
  REQ(FramebufferTexture2D);
  REQ(FramebufferRenderbuffer);
  REQ(DrawBuffers);
  REQ(ReadBuffer);
  REQ(BlitFramebuffer);
  REQ(InvalidateFramebuffer);
  REQ(ReadPixels);
  REQ(GenRenderbuffers);
  REQ(DeleteRenderbuffers);
  REQ(BindRenderbuffer);
  REQ(RenderbufferStorage);
  REQ(RenderbufferStorageMultisample);
  REQ(CreateShader);
  REQ(DeleteShader);
  REQ(ShaderSource);
  REQ(CompileShader);
  REQ(GetShaderiv);
  REQ(GetShaderInfoLog);
  REQ(CreateProgram);
  REQ(DeleteProgram);
  REQ(AttachShader);
  REQ(DetachShader);
  REQ(LinkProgram);
  REQ(UseProgram);
  REQ(GetProgramiv);
  REQ(GetProgramInfoLog);
  REQ(GetUniformBlockIndex);
  REQ(UniformBlockBinding);
  REQ(GetUniformLocation);
  REQ(Uniform1i);
  REQ(DrawArrays);
  REQ(DrawArraysInstanced);
  REQ(DrawElements);
  REQ(DrawElementsBaseVertex);
  REQ(DrawElementsInstanced);
  REQ(DrawElementsInstancedBaseVertex);
#undef REQ
  if (!ok) return false;

  load_fn(get_proc, d.DebugMessageCallback, "glDebugMessageCallback");
  load_fn(get_proc, d.ObjectLabel, "glObjectLabel");
  load_fn(get_proc, d.FramebufferTexture2DMultisampleEXT, "glFramebufferTexture2DMultisampleEXT");
  load_fn(get_proc, d.RenderbufferStorageMultisampleEXT, "glRenderbufferStorageMultisampleEXT");
  if (!load_fn(get_proc, d.TextureViewOES, "glTextureViewOES"))
    load_fn(get_proc, d.TextureViewOES, "glTextureViewEXT");

  g_dispatch = d;
  Capabilities c{};
  auto safe_str = [&](GLenum e) -> std::string {
    const auto *s = d.GetString(e);
    return s ? reinterpret_cast<const char *>(s) : "";
  };
  c.vendor = safe_str(kVendor);
  c.renderer = safe_str(kRenderer);
  c.version = safe_str(kVersion);

  GLint num_ext = 0;
  d.GetIntegerv(kNumExtensions, &num_ext);
  for (GLint i = 0; i < num_ext; ++i) {
    const auto *raw = d.GetStringi(kExtensions, static_cast<GLuint>(i));
    if (!raw) continue;
    const std::string_view ext(reinterpret_cast<const char *>(raw));
    if (ext == "GL_EXT_multisampled_render_to_texture") c.multisampled_render_to_texture = true;
    else if (ext == "GL_OES_texture_view" || ext == "GL_EXT_texture_view") c.texture_view = true;
    else if (ext == "GL_EXT_color_buffer_float") c.color_buffer_float = true;
    else if (ext == "GL_EXT_color_buffer_half_float") c.color_buffer_half_float = true;
    else if (ext == "GL_EXT_float_blend") c.float_blend = true;
    else if (ext == "GL_EXT_texture_filter_anisotropic") c.texture_filter_anisotropic = true;
  }
  if (!d.FramebufferTexture2DMultisampleEXT || !d.RenderbufferStorageMultisampleEXT)
    c.multisampled_render_to_texture = false;
  if (!d.TextureViewOES) c.texture_view = false;

  d.GetIntegerv(kMaxTextureSize, &c.max_texture_size);
  d.GetIntegerv(kMaxSamples, &c.max_samples);
  d.GetIntegerv(kUniformBufferOffsetAlignment, &c.ubo_offset_alignment);
  d.GetIntegerv(kMaxUniformBufferBindings, &c.max_ubo_bindings);
  c.max_samples = std::max(1, c.max_samples);
  c.ubo_offset_alignment = std::max(16, c.ubo_offset_alignment);
  if (c.texture_filter_anisotropic) d.GetFloatv(kMaxTextureMaxAnisotropyExt, &c.max_anisotropy);
  g_caps = std::move(c);
  return true;
}

void set_object_label(GLenum type, GLuint id, const std::string &name) noexcept {
  if (!g_dispatch.ObjectLabel || !id || name.empty()) return;
  g_dispatch.ObjectLabel(type, id, static_cast<GLsizei>(name.size()), name.c_str());
}

void defer_delete_texture(GLuint tex) noexcept {
  if (!tex) return;
  std::scoped_lock lock(g_delete_mutex);
  g_deferred_textures.push_back(tex);
}

void drain_deferred_deletes() noexcept {
  if (!g_dispatch.DeleteTextures) return;
  std::vector<GLuint> batch;
  {
    std::scoped_lock lock(g_delete_mutex);
    if (g_deferred_textures.empty()) return;
    batch.swap(g_deferred_textures);
  }
  g_dispatch.DeleteTextures(static_cast<GLsizei>(batch.size()), batch.data());
}

HeadlessEglContext::HeadlessEglContext(HeadlessEglContext &&other) noexcept
    : lib_egl_(std::exchange(other.lib_egl_, nullptr)),
      lib_gles_(std::exchange(other.lib_gles_, nullptr)),
      display_(std::exchange(other.display_, nullptr)),
      surface_(std::exchange(other.surface_, nullptr)),
      context_(std::exchange(other.context_, nullptr)) {}

HeadlessEglContext &HeadlessEglContext::operator=(HeadlessEglContext &&other) noexcept {
  if (this != &other) {
    destroy();
    lib_egl_ = std::exchange(other.lib_egl_, nullptr);
    lib_gles_ = std::exchange(other.lib_gles_, nullptr);
    display_ = std::exchange(other.display_, nullptr);
    surface_ = std::exchange(other.surface_, nullptr);
    context_ = std::exchange(other.context_, nullptr);
  }
  return *this;
}

HeadlessEglContext::~HeadlessEglContext() { destroy(); }

bool HeadlessEglContext::create() {
#if defined(__unix__) && !defined(__APPLE__)
  destroy();
  lib_egl_ = dlopen("libEGL.so.1", RTLD_LAZY | RTLD_LOCAL);
  if (!lib_egl_) lib_egl_ = dlopen("libEGL.so", RTLD_LAZY | RTLD_LOCAL);
  if (!lib_egl_) return false;
  lib_gles_ = dlopen("libGLESv2.so.2", RTLD_LAZY | RTLD_LOCAL);
  if (!lib_gles_) lib_gles_ = dlopen("libGLESv2.so", RTLD_LAZY | RTLD_LOCAL);

  auto get_platform_display = reinterpret_cast<EGLDisplay (*)(EGLenum, void *, const std::intptr_t *)>(
      dlsym(lib_egl_, "eglGetPlatformDisplay"));
  auto get_display = reinterpret_cast<EGLDisplay (*)(void *)>(dlsym(lib_egl_, "eglGetDisplay"));
  auto initialize = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLint *, EGLint *)>(dlsym(lib_egl_, "eglInitialize"));
  auto bind_api = reinterpret_cast<EGLBoolean (*)(EGLenum)>(dlsym(lib_egl_, "eglBindAPI"));
  auto choose_config = reinterpret_cast<EGLBoolean (*)(EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *)>(
      dlsym(lib_egl_, "eglChooseConfig"));
  auto create_pbuffer = reinterpret_cast<EGLSurface (*)(EGLDisplay, EGLConfig, const EGLint *)>(
      dlsym(lib_egl_, "eglCreatePbufferSurface"));
  auto create_context = reinterpret_cast<EGLContext (*)(EGLDisplay, EGLConfig, EGLContext, const EGLint *)>(
      dlsym(lib_egl_, "eglCreateContext"));
  auto make_current = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLSurface, EGLSurface, EGLContext)>(
      dlsym(lib_egl_, "eglMakeCurrent"));
  if (!initialize || !bind_api || !choose_config || !create_context || !make_current) {
    destroy();
    return false;
  }

  if (get_platform_display) display_ = get_platform_display(kEglPlatformSurfacelessMesa, nullptr, nullptr);
  if (!display_ && get_display) display_ = get_display(nullptr);
  if (!display_) {
    destroy();
    return false;
  }
  EGLint major = 0, minor = 0;
  if (!initialize(display_, &major, &minor) || !bind_api(kEglOpenglEsApi)) {
    destroy();
    return false;
  }
  const EGLint cfg_attrs[] = {
      kEglRenderableType, kEglOpenglEs3Bit,
      kEglSurfaceType, kEglPbufferBit,
      kEglRedSize, 8, kEglGreenSize, 8, kEglBlueSize, 8, kEglAlphaSize, 8,
      kEglNone,
  };
  EGLConfig cfg = nullptr;
  EGLint num_cfg = 0;
  if (!choose_config(display_, cfg_attrs, &cfg, 1, &num_cfg) || num_cfg < 1) {
    destroy();
    return false;
  }
  const EGLint ctx_attrs[] = {
      kEglContextMajorVersion, 3,
      kEglContextMinorVersion, 2,
      kEglNone,
  };
  context_ = create_context(display_, cfg, nullptr, ctx_attrs);
  if (!context_) {
    destroy();
    return false;
  }
  if (!make_current(display_, nullptr, nullptr, context_)) {
    // Fallback to a 1x1 Pbuffer if EGL_KHR_surfaceless_context is absent.
    const EGLint pb_attrs[] = {kEglWidth, 1, kEglHeight, 1, kEglNone};
    if (!create_pbuffer || !(surface_ = create_pbuffer(display_, cfg, pb_attrs)) ||
        !make_current(display_, surface_, surface_, context_)) {
      destroy();
      return false;
    }
  }
  g_active_egl_lib = lib_egl_;
  g_active_gles_lib = lib_gles_;
  return true;
#else
  return false;
#endif
}

void HeadlessEglContext::destroy() noexcept {
#if defined(__unix__) && !defined(__APPLE__)
  if (lib_egl_ && display_) {
    auto make_current = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLSurface, EGLSurface, EGLContext)>(
        dlsym(lib_egl_, "eglMakeCurrent"));
    auto destroy_context = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLContext)>(dlsym(lib_egl_, "eglDestroyContext"));
    auto destroy_surface = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLSurface)>(dlsym(lib_egl_, "eglDestroySurface"));
    auto terminate = reinterpret_cast<EGLBoolean (*)(EGLDisplay)>(dlsym(lib_egl_, "eglTerminate"));
    if (make_current) make_current(display_, nullptr, nullptr, nullptr);
    if (context_ && destroy_context) destroy_context(display_, context_);
    if (surface_ && destroy_surface) destroy_surface(display_, surface_);
    if (terminate) terminate(display_);
  }
  if (g_active_egl_lib == lib_egl_) g_active_egl_lib = nullptr;
  if (g_active_gles_lib == lib_gles_) g_active_gles_lib = nullptr;
  if (lib_gles_) dlclose(lib_gles_);
  if (lib_egl_) dlclose(lib_egl_);
  lib_gles_ = nullptr;
  lib_egl_ = nullptr;
  display_ = nullptr;
  surface_ = nullptr;
  context_ = nullptr;
#endif
}

void *HeadlessEglContext::get_proc_address(const char *name) noexcept {
#if defined(__unix__) && !defined(__APPLE__)
  if (g_active_egl_lib) {
    auto egl_gpa = reinterpret_cast<void *(*)(const char *)>(dlsym(g_active_egl_lib, "eglGetProcAddress"));
    if (egl_gpa) {
      if (void *fn = egl_gpa(name)) return fn;
    }
  }
  if (g_active_gles_lib) {
    if (void *fn = dlsym(g_active_gles_lib, name)) return fn;
  }
#endif
  return nullptr;
}

} // namespace auroreengine::gles
