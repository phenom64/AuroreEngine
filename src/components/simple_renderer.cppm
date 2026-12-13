/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <ranges>
#include <span>
#include <vector>
#include <stdexcept>

#include <iostream>

export module auroreengine:components.simple_renderer;

import :rhi;
import :shaders;
import :texture;
import :utils;

import glm;

namespace auroreengine {


export struct simple_params {
    std::array<glm::vec2, 4> blur;
    std::array<float, 4> border_radius;

    float aspect_ratio = std::numeric_limits<float>::quiet_NaN();

    // Pixel-space shape, used when radius_px or edge_falloff_px is set:
    // antialiased rounded corners of radius_px, and optionally an edge
    // profile. A positive edge_falloff_px gives an inner glow: alpha is full
    // along the edge and decays exponentially towards edge_fill inside. A
    // negative one gives an outer glow (halo or soft shadow) decaying outside
    // a shape inset_px inside the quad, so the quad must leave room for it.
    // renderRect fills size_px from the frame size; quads supply it themselves.
    float radius_px = 0.0f;
    float edge_falloff_px = 0.0f;
    float edge_fill = 1.0f;
    glm::vec2 size_px{0.0f, 0.0f};
    float inset_px = 0.0f;
};
static_assert(offsetof(simple_params, radius_px) == 52 && offsetof(simple_params, size_px) == 64 &&
    offsetof(simple_params, inset_px) == 72,
    "simple_params must match the std430 push-constant layout in simple_renderer.frag");

export class simple_renderer {
    public:
        struct vertex_data {
            glm::vec2 position;
            glm::vec4 color;
            glm::vec2 tex_coords;
        };
        using params = simple_params;

        simple_renderer(rhi::Device& device, rhi::Extent2D frameSize) : device(&device) { set_target_extent(frameSize); }
        ~simple_renderer() = default;

        // Update coordinate conversion without rebuilding resident resources.
        void set_target_extent(rhi::Extent2D extent) {
            if (extent.width == 0 || extent.height == 0)
                throw std::invalid_argument("Simple renderer target extent must be nonzero");
            frameSize = extent;
            aspectRatio = static_cast<double>(extent.width) / extent.height;
        }

        // Builds the pipeline (once) and compiles it for `passes` ahead of use.
        void preload(std::span<const rhi::PassRef> passes) {
            if(!pipeline) {
                pipeline = device->create_pipeline({
                    .vertex = shaders::simple_renderer::vert(),
                    .fragment = shaders::simple_renderer::frag(),
                    .vertex_bindings = {{.binding = 0, .stride = sizeof(vertex_data)}},
                    .vertex_attributes = {
                        {.location = 0, .format = rhi::VertexFormat::Float2, .offset = offsetof(vertex_data, position)},
                        {.location = 1, .format = rhi::VertexFormat::Float4, .offset = offsetof(vertex_data, color)},
                        {.location = 2, .format = rhi::VertexFormat::Float2, .offset = offsetof(vertex_data, tex_coords)},
                    },
                    .push_constant_size = sizeof(params),
                    .blend = rhi::BlendState::alpha(),
                    .debug_name = "Simple Renderer Pipeline",
                });
            }
            pipeline.prepare(passes);
        }

        void renderGeneric(rhi::CommandList& cmd, std::ranges::range auto vertices, params p = {})
            requires(std::same_as<std::ranges::range_value_t<decltype(vertices)>, vertex_data>)
        {
            const auto count = static_cast<unsigned int>(std::ranges::size(vertices));
            if(count == 0) return;
            if(count > vertexCount) throw std::runtime_error("Simple renderer vertex budget exhausted");
            cmd.bind_pipeline(pipeline);
            if constexpr (std::ranges::contiguous_range<decltype(vertices)>) {
                cmd.bind_vertex_data(0, std::ranges::data(vertices), sizeof(vertex_data) * count);
            } else {
                const std::vector<vertex_data> staged(std::ranges::begin(vertices), std::ranges::end(vertices));
                cmd.bind_vertex_data(0, staged.data(), sizeof(vertex_data) * count);
            }
            cmd.push_constants(p);
            cmd.draw(count);
        }

        void renderQuad(rhi::CommandList& cmd, std::ranges::range auto vertices, params p = {})
            requires(std::same_as<std::ranges::range_value_t<decltype(vertices)>, vertex_data>)
        {
            std::array<vertex_data, 6> quad = {
                vertices[0], vertices[1], vertices[2],
                vertices[1], vertices[3], vertices[2],
            };
            renderGeneric(cmd, quad, p);
        }

        void renderRect(rhi::CommandList& cmd, glm::vec2 position, glm::vec2 size, glm::vec4 color, params p = {}) {
            std::array vertices = {
                vertex_data{position + glm::vec2(0.0f, 0.0f), color, glm::vec2(0.0f, 0.0f)},
                vertex_data{position + glm::vec2(size.x, 0.0f), color, glm::vec2(1.0f, 0.0f)},
                vertex_data{position + glm::vec2(0.0f, size.y), color, glm::vec2(0.0f, 1.0f)},
                vertex_data{position + glm::vec2(size.x, size.y), color, glm::vec2(1.0f, 1.0f)},
            };
            if(p.aspect_ratio != p.aspect_ratio) {
                p.aspect_ratio = aspectRatio * (size.x/size.y);
            }
            if((p.radius_px > 0.0f || p.edge_falloff_px != 0.0f) && p.size_px.x <= 0.0f) {
                p.size_px = {size.x * static_cast<float>(frameSize.width), size.y * static_cast<float>(frameSize.height)};
            }
            renderQuad(cmd, vertices, p);
        }
    private:
        constexpr static unsigned int vertexCount = 4096;

        rhi::Device* device;
        rhi::Extent2D frameSize;
        double aspectRatio;
        rhi::Pipeline pipeline;
};

}
