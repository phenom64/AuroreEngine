/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

export module auroreengine:shaders;

import :rhi;

export namespace auroreengine::shaders {

namespace font_renderer {
    rhi::ShaderBlob vert();
    rhi::ShaderBlob frag();
}

namespace image_renderer {
    rhi::ShaderBlob vert();
    rhi::ShaderBlob frag();
    rhi::ShaderBlob frag_glass();
    rhi::ShaderBlob triangles_vert();
    rhi::ShaderBlob triangles_batch_vert();
    rhi::ShaderBlob triangles_frag();
}

namespace simple_renderer {
    rhi::ShaderBlob vert();
    rhi::ShaderBlob frag();
}

namespace backdrop_blur {
    rhi::ShaderBlob vert();
    rhi::ShaderBlob frag();
}

namespace video_surface {
    rhi::ShaderBlob vert();
    rhi::ShaderBlob frag();
}

}
