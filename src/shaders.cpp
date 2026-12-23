/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <array>

module auroreengine;

import :rhi;

// Embed shaders here, not in module interfaces: clang 19 crashes emitting a
// #embed array there unless it is in an unnamed namespace.
namespace auroreengine::shaders {

namespace font_renderer {
    // Instanced glyph quads (the former geometry-shader path is gone: GLES 3.2
    // targets like Mali-G31 lack geometry shaders).
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/font_renderer.compat.vert.blob"
    };
    constexpr char frag_array[] = {
    #embed "shaders/font_renderer.frag.blob"
    };
    #pragma clang diagnostic pop

    rhi::ShaderBlob vert() { return rhi::shader<std::to_array(vert_array)>(); }
    rhi::ShaderBlob frag() { return rhi::shader<std::to_array(frag_array)>(); }
}

namespace image_renderer {
    // Every image draw binds its texture in a per-draw set (the compat
    // shaders); bindless texture arrays are not used, which keeps the same
    // path on GLES 3.2.
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/image_renderer.vert.blob"
    };
    constexpr char frag_compat_array[] = {
    #embed "shaders/image_renderer.compat.frag.blob"
    };
    constexpr char frag_glass_array[] = {
    #embed "shaders/image_renderer.glass.frag.blob"
    };
    constexpr char triangles_vert_array[] = {
    #embed "shaders/image_renderer.triangles.vert.blob"
    };
    constexpr char triangles_batch_vert_array[] = {
    #embed "shaders/image_renderer.triangles.batch.vert.blob"
    };
    constexpr char triangles_frag_compat_array[] = {
    #embed "shaders/image_renderer.triangles.compat.frag.blob"
    };
    #pragma clang diagnostic pop

    rhi::ShaderBlob vert() { return rhi::shader<std::to_array(vert_array)>(); }
    rhi::ShaderBlob frag() { return rhi::shader<std::to_array(frag_compat_array)>(); }
    rhi::ShaderBlob frag_glass() { return rhi::shader<std::to_array(frag_glass_array)>(); }
    rhi::ShaderBlob triangles_vert() { return rhi::shader<std::to_array(triangles_vert_array)>(); }
    rhi::ShaderBlob triangles_batch_vert() { return rhi::shader<std::to_array(triangles_batch_vert_array)>(); }
    rhi::ShaderBlob triangles_frag() { return rhi::shader<std::to_array(triangles_frag_compat_array)>(); }
}

namespace simple_renderer {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/simple_renderer.vert.blob"
    };
    constexpr char frag_array[] = {
    #embed "shaders/simple_renderer.frag.blob"
    };
    #pragma clang diagnostic pop

    rhi::ShaderBlob vert() { return rhi::shader<std::to_array(vert_array)>(); }
    rhi::ShaderBlob frag() { return rhi::shader<std::to_array(frag_array)>(); }
}

namespace backdrop_blur {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/rhi_fullscreen.vert.blob"
    };
    constexpr char frag_array[] = {
    #embed "shaders/backdrop_blur.frag.blob"
    };
    #pragma clang diagnostic pop

    rhi::ShaderBlob vert() { return rhi::shader<std::to_array(vert_array)>(); }
    rhi::ShaderBlob frag() { return rhi::shader<std::to_array(frag_array)>(); }
}

namespace video_surface {
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wc23-extensions"
    constexpr char vert_array[] = {
    #embed "shaders/rhi_fullscreen.vert.blob"
    };
    constexpr char frag_array[] = {
    #embed "shaders/video_surface.frag.blob"
    };
    #pragma clang diagnostic pop

    rhi::ShaderBlob vert() { return rhi::shader<std::to_array(vert_array)>(); }
    rhi::ShaderBlob frag() { return rhi::shader<std::to_array(frag_array)>(); }
}

}
