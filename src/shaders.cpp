/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <array>
#include <cstdint>

module auroreengine;

import :rhi;
import :utils;
import vulkan_hpp;

namespace auroreengine::shaders {

namespace font_renderer {
    // Instanced glyph quads (the former geometry-shader path is gone: GLES 3.2
    // targets like Mali-G31 lack geometry shaders).
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/font_renderer.compat.vert.spv"
    };
    constexpr char frag_array[] = {
    #embed "shaders/font_renderer.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr auto vert_shader = convert<std::to_array(vert_array), uint32_t>();
    constexpr auto frag_shader = convert<std::to_array(frag_array), uint32_t>();

    rhi::ShaderBlob vert() { return {.spirv = vert_shader}; }
    rhi::ShaderBlob frag() { return {.spirv = frag_shader}; }
}

namespace image_renderer {
    // Every image draw binds its texture in a per-draw set (the compat
    // shaders); bindless texture arrays are not used, which keeps the same
    // path on GLES 3.2.
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/image_renderer.vert.spv"
    };
    constexpr char frag_compat_array[] = {
    #embed "shaders/image_renderer.compat.frag.spv"
    };
    constexpr char frag_glass_array[] = {
    #embed "shaders/image_renderer.glass.frag.spv"
    };
    constexpr char triangles_vert_array[] = {
    #embed "shaders/image_renderer.triangles.vert.spv"
    };
    constexpr char triangles_batch_vert_array[] = {
    #embed "shaders/image_renderer.triangles.batch.vert.spv"
    };
    constexpr char triangles_frag_compat_array[] = {
    #embed "shaders/image_renderer.triangles.compat.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr auto vert_shader = convert<std::to_array(vert_array), uint32_t>();
    constexpr auto frag_compat_shader = convert<std::to_array(frag_compat_array), uint32_t>();
    constexpr auto frag_glass_shader = convert<std::to_array(frag_glass_array), uint32_t>();
    constexpr auto triangles_vert_shader = convert<std::to_array(triangles_vert_array), uint32_t>();
    constexpr auto triangles_batch_vert_shader = convert<std::to_array(triangles_batch_vert_array), uint32_t>();
    constexpr auto triangles_frag_compat_shader = convert<std::to_array(triangles_frag_compat_array), uint32_t>();

    rhi::ShaderBlob vert() { return {.spirv = vert_shader}; }
    rhi::ShaderBlob frag() { return {.spirv = frag_compat_shader}; }
    rhi::ShaderBlob frag_glass() { return {.spirv = frag_glass_shader}; }
    rhi::ShaderBlob triangles_vert() { return {.spirv = triangles_vert_shader}; }
    rhi::ShaderBlob triangles_batch_vert() { return {.spirv = triangles_batch_vert_shader}; }
    rhi::ShaderBlob triangles_frag() { return {.spirv = triangles_frag_compat_shader}; }
}

namespace simple_renderer {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/simple_renderer.vert.spv"
    };
    constexpr char frag_array[] = {
    #embed "shaders/simple_renderer.frag.spv"
    };
    #pragma clang diagnostic pop

    constexpr std::array vert_shader = convert<std::to_array(vert_array), uint32_t>();
    constexpr std::array frag_shader = convert<std::to_array(frag_array), uint32_t>();

    rhi::ShaderBlob vert() { return {.spirv = vert_shader}; }
    rhi::ShaderBlob frag() { return {.spirv = frag_shader}; }
}

}
