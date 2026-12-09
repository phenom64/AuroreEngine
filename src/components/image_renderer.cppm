/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <vector>
#include <array>
#include <cstdint>
#include <span>
#include <atomic>
#include <bit>
#include <memory>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>

export module auroreengine:components.image_renderer;

import :rhi;
import :shaders;
import :texture;
import :utils;

import glm;

namespace auroreengine {

export class image_renderer {
    public:
        // Positions use normalized screen x/y, Vulkan depth z, and clip-space w.
        // UVs and colours are perspective-correctly interpolated by the GPU.
        struct textured_vertex {
            glm::vec4 position;
            glm::vec2 uv;
            glm::vec4 color{1.0f};
        };

        image_renderer(rhi::Device& device, rhi::Extent2D frameSize) : device(&device) { set_target_extent(frameSize); }
        ~image_renderer() = default;

        // Meshes upload through the frame ring as vertex buffers (one draw per
        // ring chunk). Without batching every triangle is a push-constant draw.
        void set_mesh_batching(bool enabled) noexcept { batched = enabled; }

        // Update coordinate conversion without rebuilding resident resources.
        void set_target_extent(rhi::Extent2D extent) {
            if (extent.width == 0 || extent.height == 0)
                throw std::invalid_argument("Image renderer target extent must be nonzero");
            frameSize = extent;
            aspectRatio = static_cast<double>(extent.width) / extent.height;
        }

        // Builds the pipelines (once) and compiles them for `passes`.
        void preload(std::span<const rhi::PassRef> passes) {
            if(!pipeline) create_pipelines();
            pipeline.prepare(passes);
            pipelineGlass.prepare(passes);
            for(auto& p : trianglePipelines) p.prepare(passes);
            for(auto& p : batchedTrianglePipelines) p.prepare(passes);
        }

        void setOutputEncoded(bool encoded) noexcept { outputEncoding=encoded?1u:0u; }
        void setGlassBackground(rhi::TextureRef view) { glassBackgroundView = view; }
        void setGlassMaterial(rhi::TextureRef ambientView, rhi::TextureRef environmentView) {
            glassAmbientView = ambientView;
            glassEnvironmentView = environmentView;
        }

        // Glass icon variant: imported xmb-web normal map + live background.
        void renderImageGlass(rhi::CommandList& cmd, rhi::TextureRef iconView,
                              float x, float y, float scaleX, float scaleY, glm::vec4 color = glm::vec4(1.0,1.0,1.0,1.0),unsigned mode=0)
        {
            if(!iconView) return;
            cmd.bind_pipeline(pipelineGlass);
            cmd.bind_texture(0, iconView, sampler);
            cmd.bind_texture(1, glassAmbientView ? glassAmbientView : iconView, sampler);
            cmd.bind_texture(2, glassEnvironmentView ? glassEnvironmentView : iconView, sampler);
            cmd.bind_texture(3, glassBackgroundView ? glassBackgroundView : iconView, sampler);
            cmd.push_constants(quad_push(x, y, scaleX / aspectRatio, scaleY, color, mode));
            cmd.draw(4);
        }
        void renderGlassFrame(rhi::CommandList& cmd,float x,float y,float width,float height,float opacity) {
            if(!glassBackgroundView) return;
            renderImageGlass(cmd,glassBackgroundView,x,y,width,height,{1,1,1,opacity},1);
        }
        void renderImage(rhi::CommandList& cmd, rhi::TextureRef view, float x, float y, float scaleX, float scaleY, glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0)) {
            if(!view) return;
            draw_quad(cmd, view, quad_push(x, y, scaleX / aspectRatio, scaleY, color, 0));
        }
        void renderImage(rhi::CommandList& cmd, const texture& texture, float x, float y, float scaleX = 1.0, float scaleY = 1.0, glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0)) {
            if(!texture.loaded) return;
            renderImage(cmd, rhi::texture_ref(texture), x, y, scaleX, scaleY, color);
        }
        void renderImageSized(rhi::CommandList& cmd, rhi::TextureRef view, float x, float y, int width, int height, glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0)) {
            if(!view) return;
            const double scaleX = static_cast<double>(width) / frameSize.width;
            const double scaleY = static_cast<double>(height) / frameSize.height;
            draw_quad(cmd, view, quad_push(x, y, scaleX, scaleY, color, 0));
        }
        void renderImageSized(rhi::CommandList& cmd, const texture& texture, float x, float y, int width = -1, int height = -1, glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0)) {
            if(!texture.loaded) return;
            renderImageSized(cmd, rhi::texture_ref(texture), x, y, width == -1 ? texture.width : width, height == -1 ? texture.height : height, color);
        }

        // Explicit screen-space triangles with perspective-correct UVs, vertex
        // tint, optional additive blending and depth testing (needs a pass
        // with a depth attachment).
        void renderTexturedTriangles(rhi::CommandList& cmd, rhi::TextureRef view, std::span<const textured_vertex> vertices,
            glm::vec4 tint=glm::vec4(1),bool additive=false,bool depth=false) {
            if(!view || vertices.empty()) return;
            if(vertices.size()%3!=0) throw std::invalid_argument("Textured triangle vertex count must be divisible by three");
            const auto variant=(depth?2u:0u)+(additive?1u:0u);
            cmd.bind_pipeline(batched?batchedTrianglePipelines[variant]:trianglePipelines[variant]);
            cmd.bind_texture(0, view, sampler);
            TrianglePush push{};push.index=0;push.encoding=outputEncoding;
            if(batched) {
                // The batch vertex shader reads vertex buffers; the shared
                // fragment shader needs only the encoding at offset 124.
                cmd.push_constants(push);
                renderMeshBatches(cmd,vertices,tint);
                return;
            }
            for(std::size_t first=0;first<vertices.size();first+=3) {
                const auto triangle=vertices.subspan(first,3);
                if(!validTriangle(triangle)) continue;
                for(std::size_t i=0;i<3;++i) {
                    push.positions[i]=triangle[i].position;push.colors[i]=triangle[i].color*tint;push.uvs[i]=triangle[i].uv;
                }
                cmd.push_constants(push);
                cmd.draw(3);
            }
        }
        void renderTexturedTriangles(rhi::CommandList& cmd, const texture& image,std::span<const textured_vertex> vertices,
            glm::vec4 tint=glm::vec4(1),bool additive=false,bool depth=false) {
            if(!image.loaded.load(std::memory_order_acquire)) return;
            renderTexturedTriangles(cmd,rhi::texture_ref(image),vertices,tint,additive,depth);
        }
    private:
        struct QuadPush {
            glm::mat4 matrix;
            glm::vec4 color;
            unsigned int index;
            unsigned int encoding;
        };
        struct TrianglePush {
            std::array<glm::vec4,3> positions;
            std::array<glm::vec4,3> colors;
            std::array<glm::vec2,3> uvs;
            std::uint32_t index;
            std::uint32_t encoding;
        };
        static_assert(offsetof(TrianglePush,colors)==48);
        static_assert(offsetof(TrianglePush,uvs)==96);
        static_assert(offsetof(TrianglePush,index)==120);
        static_assert(sizeof(TrianglePush)<=128);

        QuadPush quad_push(float x, float y, double scaleX, double scaleY, glm::vec4 color, unsigned index) const {
            const glm::vec2 pos = glm::vec2(x, y)*2.0f - glm::vec2(1.0f);
            QuadPush push{};
            push.matrix = glm::mat4(1.0f);
            push.matrix = glm::translate(push.matrix, glm::vec3(pos, 0.0f));
            push.matrix = glm::scale(push.matrix, glm::vec3(scaleX, scaleY, 1.0f));
            push.index = index;
            push.color = color;
            push.encoding = outputEncoding;
            return push;
        }
        void draw_quad(rhi::CommandList& cmd, rhi::TextureRef view, const QuadPush& push) {
            cmd.bind_pipeline(pipeline);
            cmd.bind_texture(0, view, sampler);
            cmd.push_constants(push);
            cmd.draw(4);
        }

        void create_pipelines() {
            // Linear filtering, repeat addressing, base level only.
            sampler = device->create_sampler({.mag_filter = rhi::Filter::Linear, .min_filter = rhi::Filter::Linear,
                .mipmap_mode = rhi::MipmapMode::Linear, .address_u = rhi::AddressMode::Repeat,
                .address_v = rhi::AddressMode::Repeat, .address_w = rhi::AddressMode::Repeat,
                .max_anisotropy = 0.0F, .min_lod = 0.0F, .max_lod = 0.0F});
            const auto texture_binding = [](std::uint32_t b) {
                return rhi::BindingDesc{.binding = b, .type = rhi::BindingType::Texture, .stages = rhi::ShaderStage::Fragment};
            };
            pipeline = device->create_pipeline({
                .vertex = shaders::image_renderer::vert(),
                .fragment = shaders::image_renderer::frag(),
                .bindings = {texture_binding(0)},
                .push_constant_size = sizeof(QuadPush),
                .topology = rhi::Topology::TriangleStrip,
                .blend = rhi::BlendState::alpha(),
                .debug_name = "Image Renderer Pipeline",
            });
            // The glass fragment shader outputs premultiplied colour, matching
            // xmb-web's icon canvas blendFunc(ONE, ONE_MINUS_SRC_ALPHA), so
            // translucent icons reveal the live background.
            pipelineGlass = device->create_pipeline({
                .vertex = shaders::image_renderer::vert(),
                .fragment = shaders::image_renderer::frag_glass(),
                .bindings = {texture_binding(0), texture_binding(1), texture_binding(2), texture_binding(3)},
                .push_constant_size = sizeof(QuadPush),
                .topology = rhi::Topology::TriangleStrip,
                .blend = rhi::BlendState::premultiplied_alpha(),
                .debug_name = "Image Renderer Glass Pipeline",
            });
            for(unsigned int variant=0;variant<4;++variant) {
                const bool additive=(variant&1)!=0,depth=(variant&2)!=0;
                auto blend = rhi::BlendState::alpha();
                if(additive) blend.dst_color = rhi::BlendFactor::One;
                rhi::PipelineDesc desc{
                    .vertex = shaders::image_renderer::triangles_vert(),
                    .fragment = shaders::image_renderer::triangles_frag(),
                    .bindings = {texture_binding(0)},
                    .push_constant_size = sizeof(TrianglePush),
                    .depth_test = depth,
                    .depth_write = depth,
                    .depth_compare = rhi::CompareOp::LessOrEqual,
                    .blend = blend,
                    .debug_name = "Textured triangle pipeline",
                };
                trianglePipelines[variant] = device->create_pipeline(desc);
                desc.vertex = shaders::image_renderer::triangles_batch_vert();
                desc.vertex_bindings = {{.binding = 0, .stride = sizeof(textured_vertex)}};
                desc.vertex_attributes = {
                    {.location = 0, .format = rhi::VertexFormat::Float4, .offset = offsetof(textured_vertex, position)},
                    {.location = 1, .format = rhi::VertexFormat::Float2, .offset = offsetof(textured_vertex, uv)},
                    {.location = 2, .format = rhi::VertexFormat::Float4, .offset = offsetof(textured_vertex, color)},
                };
                desc.debug_name = "Batched textured triangle pipeline";
                batchedTrianglePipelines[variant] = device->create_pipeline(desc);
            }
        }

        static bool validTriangle(std::span<const textured_vertex> vertices) {
            for(const auto& vertex:vertices) {
                if(vertex.position.w<=0 || !std::isfinite(vertex.uv.x) || !std::isfinite(vertex.uv.y)) return false;
                for(int component=0;component<4;++component)
                    if(!std::isfinite(vertex.position[component]) || !std::isfinite(vertex.color[component])) return false;
            }
            return true;
        }
        // Valid triangles, tinted, in draws that each fit one ring chunk.
        void renderMeshBatches(rhi::CommandList& cmd,std::span<const textured_vertex> vertices,glm::vec4 tint) {
            constexpr std::size_t per_draw = (rhi::kTransientChunkSize / sizeof(textured_vertex)) / 3 * 3;
            std::vector<textured_vertex> staged;
            staged.reserve(std::min(vertices.size(), per_draw));
            const auto submit = [&] {
                if(staged.empty()) return;
                cmd.bind_vertex_data(0, staged.data(), staged.size() * sizeof(textured_vertex));
                cmd.draw(static_cast<std::uint32_t>(staged.size()));
                staged.clear();
            };
            for(std::size_t first=0;first<vertices.size();first+=3) {
                const auto triangle=vertices.subspan(first,3);
                if(!validTriangle(triangle)) continue;
                if(staged.size()+3>per_draw) submit();
                for(const auto& vertex:triangle) { auto& output=staged.emplace_back(vertex);output.color*=tint; }
            }
            submit();
        }

        rhi::Device* device;
        rhi::Extent2D frameSize;
        double aspectRatio;
        unsigned outputEncoding{};
        bool batched{false};

        rhi::Sampler sampler;
        rhi::Pipeline pipeline;
        rhi::Pipeline pipelineGlass;
        std::array<rhi::Pipeline,4> trianglePipelines;
        std::array<rhi::Pipeline,4> batchedTrianglePipelines;
        rhi::TextureRef glassAmbientView{};
        rhi::TextureRef glassEnvironmentView{};
        rhi::TextureRef glassBackgroundView{};
};

}
