/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <array>
#include <algorithm>
#include <functional>
#include <cassert>
#include <cmath>
#include <cstring>
#include <cuchar>
#include <future>
#include <memory>
#include <string_view>
#include <string>
#include <unordered_map>
#include <vector>
#include <span>
#include <version>
#include <limits>
#include <cstdint>
#include <unordered_set>
#include <stdexcept>

#include <glm/ext/vector_int2.hpp>

#include <ft2build.h>
#include <freetype/freetype.h>
#ifdef AUROREENGINE_USE_HARFBUZZ
#include <harfbuzz/hb.h>
#include <harfbuzz/hb-ft.h>
#include "font_shaping.hpp"
#include "font_staging.hpp"
#endif

export module auroreengine:components.font_renderer;

import :resource_loader;
import :rhi;
import :shaders;
import :texture;
import :utils;

import spdlog;
import glm;
import vulkan_hpp;
import vma;

namespace auroreengine {

namespace {
constexpr int glyph_padding = 8;
// Bake shadow and halo coverage once at upload time. Styled text still uses
// one glyph draw and two texture samples, with no intermediate render targets.
std::vector<uint8_t> bake_glyph(const FT_Bitmap& bitmap) {
    const int w=bitmap.width+2*glyph_padding, h=bitmap.rows+2*glyph_padding;
    std::vector<uint8_t> result(w*h*4,0);
    std::vector<float> base(w*h,0), tmp(w*h);
    for(int y=0;y<static_cast<int>(bitmap.rows);++y) for(int x=0;x<static_cast<int>(bitmap.width);++x)
        base[(y+glyph_padding)*w+x+glyph_padding]=bitmap.buffer[y*bitmap.pitch+x]/255.0f;
    for(int i=0;i<w*h;++i) result[i*4]=result[i*4+3]=static_cast<uint8_t>(base[i]*255);
    for(int channel=1;channel<=2;++channel) {
        const int radius=channel==1?3:7;
        const float sigma=channel==1?1.2f:2.8f;
        std::array<float,15> kernel{}; float sum=0;
        for(int k=-radius;k<=radius;++k) { const float weight=std::exp(-k*k/(2*sigma*sigma)); kernel[k+radius]=weight;sum+=weight; }
        const float invSum = 1.0f / sum;
        for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
            float v=0; for(int k=-radius;k<=radius;++k) if(x+k>=0&&x+k<w) v+=base[y*w+x+k]*kernel[k+radius];
            tmp[y*w+x]=v*invSum;
        }
        for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
            float v=0; for(int k=-radius;k<=radius;++k) if(y+k>=0&&y+k<h) v+=tmp[(y+k)*w+x]*kernel[k+radius];
            result[(y*w+x)*4+channel]=static_cast<uint8_t>(std::clamp(v*invSum*255.0f,0.0f,255.0f));
        }
    }
    return result;
}
}

struct ft_library_wrapper {
    FT_Library lib{};
    ft_library_wrapper() {
        if(FT_Init_FreeType(&lib)) {
            throw std::runtime_error("Failed to initialize FreeType library");
        }
    }
    ~ft_library_wrapper() {
        spdlog::debug("Destroying FreeType library");
        FT_Done_FreeType(lib);
    }
    FT_Library get() {
        return lib;
    }
    const FT_Library get() const {
        return lib;
    }
};
struct ft_face_wrapper {
    FT_Face face{};
    ft_face_wrapper(FT_Library lib, const std::string& fontName) {
        if(FT_New_Face(lib, fontName.c_str(), 0, &face)) {
            throw std::runtime_error("Failed to load font face");
        }
    }
    ~ft_face_wrapper() {
        spdlog::debug("Destroying font face");
        FT_Done_Face(face);
    }
    FT_Face get() {
        return face;
    }
    [[nodiscard]] const FT_Face get() const {
        return face;
    }
};

export class font_renderer {
    public:
        static constexpr char default_start_char = 32;
        static constexpr char default_end_char = 127;
        static constexpr size_t default_max_characters = 1024;
        static constexpr size_t default_max_texts = 128;
        static constexpr size_t default_max_glyphs = 16384;

        font_renderer(std::string  font_name, int font_size,
            rhi::Device& rhiDevice, rhi::Extent2D frameSize)
            : rhiDevice(&rhiDevice), device(rhi::interop::native_device(rhiDevice)),
              allocator(rhi::interop::native_allocator(rhiDevice)),
              fontName(std::move(font_name)), fontSize(font_size) { set_target_extent(frameSize); }

        // Optional compact sizing before preload() (e.g. small wordmark atlases or low-RAM profiles).
        void set_atlas_size(int width, int height) {
            if(textureReady.valid()) throw std::logic_error("Set atlas size before font preload");
            if(width <= 0 || height <= 0) throw std::invalid_argument("Font atlas dimensions must be positive");
            atlasWidthOverride = width;
            atlasHeightOverride = height;
        }
        void set_max_glyphs(size_t count) {
            if(count == 0) throw std::invalid_argument("Font max glyphs must be positive");
            maxGlyphsOverride = count;
        }
        ~font_renderer() {
            // loadTexture owns a raw destination pointer until its future resolves.
            // Keep that texture and the loader callback's atlas alive through completion.
            if(textureReady.valid()) textureReady.wait();
        }

        // Keep the atlas and shaped-text cache while updating coordinate conversion.
        void set_target_extent(rhi::Extent2D extent) {
            if (extent.width == 0 || extent.height == 0)
                throw std::invalid_argument("Font renderer target extent must be nonzero");
            aspectRatio = static_cast<double>(extent.width) / extent.height;
        }
        struct text_cache_statistics {
            std::uint64_t hits{},misses{},evictions{};
            std::size_t entries{},glyphs{};
        };
        [[nodiscard]] text_cache_statistics textCacheStatistics() const {
#ifdef AUROREENGINE_USE_HARFBUZZ
            return {shapeHits,shapeMisses,shapeEvictions,shapeCache.size(),cachedGlyphCount};
#else
            return {};
#endif
        }

#ifdef AUROREENGINE_USE_HARFBUZZ
        // Record before a render pass, submitting atlas updates in graphics-queue order.
        // Append-only staging keeps every recorded copy immutable until this atlas is retired.
        void stage_glyphs(rhi::CommandList& commands, std::string_view text)
        {
            if(!shaper) return;
            shape_text(text);
            stage_glyphs(commands);
        }

        // Drain glyphs requested by prior measurement/draw calls. An unseen run
        // encountered inside a render pass becomes drawable after the next drain.
        void stage_glyphs(rhi::CommandList& commands)
        {
            if(!shaper || !textureReady.valid()) return;
            // Partial atlas updates into the loader-owned texture.
            const vk::CommandBuffer cmd = rhi::interop::native(commands);
            if(textureReady.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            textureReady.get();
            std::vector<detail::font_shaper::glyph_id> missing;
            missing.reserve(pendingGlyphs.size());
            for(const auto key : pendingGlyphs)
                if(!atlas->glyphs.contains(key)) missing.push_back(key);
            if(missing.empty()) return;
            const auto atlasBytes = static_cast<vk::DeviceSize>(atlas->width) * atlas->height * 4;
            const auto atom = allocator.getPhysicalDeviceProperties()->limits.nonCoherentAtomSize;
            const auto ensure_staging_chunk = [&](vk::DeviceSize required) {
                if(glyphStagingMap && glyphStagingUsed + required <= glyphStagingSize) return;
                if(glyphStagingBuf) {
                    retiredGlyphStaging.push_back({std::move(glyphStagingAlloc), std::move(glyphStagingBuf), std::move(glyphStagingMap)});
                }
                const vk::DeviceSize defaultChunk = std::min<vk::DeviceSize>(atlasBytes, 1024ull * 1024ull);
                glyphStagingSize = std::max(defaultChunk, aligned_size(required, std::max<vk::DeviceSize>(atom, 4096)));
                vk::BufferCreateInfo info({}, glyphStagingSize, vk::BufferUsageFlagBits::eTransferSrc);
                vma::AllocationCreateInfo memoryInfo({}, vma::MemoryUsage::eCpuToGpu);
                auto [buffer, memory] = allocator.createBufferUnique(info, memoryInfo);
                glyphStagingBuf = std::move(buffer);
                glyphStagingAlloc = std::move(memory);
                glyphStagingMap = std::make_unique<vma::MemoryMapping>(allocator, glyphStagingAlloc.get());
                glyphStagingUsed = 0;
            };
            struct Pending { detail::font_shaper::glyph_id key; HBGlyph glyph; std::vector<uint8_t> pixels; vk::DeviceSize offset; };
            std::vector<Pending> pending;
            pending.reserve(missing.size());
            const auto oldX = atlas->packX, oldY = atlas->packY, oldShelf = atlas->packShelfH;
            vk::DeviceSize totalPixelsBytes = 0;
            try {
                for(auto key : missing) {
                    auto raster = rasterize_glyph(*atlas, shaper->face(detail::font_shaper::face_index(key)),
                                                  detail::font_shaper::glyph_index(key));
                    totalPixelsBytes += aligned_size(raster.pixels.size(), 4);
                    pending.push_back({key, raster.glyph, std::move(raster.pixels), 0});
                }
            } catch(...) {
                atlas->packX = oldX; atlas->packY = oldY; atlas->packShelfH = oldShelf;
                throw;
            }
            if(totalPixelsBytes > 0) {
                ensure_staging_chunk(totalPixelsBytes + std::max<vk::DeviceSize>(atom, 64));
                detail::font_staging_batch batch(glyphStagingUsed, glyphStagingSize, atom);
                auto* base = static_cast<uint8_t*>(glyphStagingMap->get());
                std::vector<vk::BufferImageCopy> copies;
                copies.reserve(pending.size());
                for(auto& entry : pending) {
                    if(!entry.pixels.empty()) {
                        entry.offset = batch.append(entry.pixels.size());
                        std::memcpy(base + entry.offset, entry.pixels.data(), entry.pixels.size());
                    }
                    if(entry.glyph.bitmapSize.x && entry.glyph.bitmapSize.y) {
                        copies.emplace_back(entry.offset, 0, 0,
                            vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
                            vk::Offset3D(entry.glyph.atlasPos.x, entry.glyph.atlasPos.y, 0),
                            vk::Extent3D(entry.glyph.bitmapSize.x, entry.glyph.bitmapSize.y, 1));
                    }
                }
                if(!copies.empty()) {
                    allocator.flushAllocation(glyphStagingAlloc.get(), batch.flush_begin(), batch.reserved_end() - batch.flush_begin());
                    cmd.pipelineBarrier(vk::PipelineStageFlagBits::eFragmentShader, vk::PipelineStageFlagBits::eTransfer,
                        {}, {}, {}, vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eShaderRead, vk::AccessFlagBits::eTransferWrite,
                            vk::ImageLayout::eShaderReadOnlyOptimal, vk::ImageLayout::eTransferDstOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored, fontTexture->image,
                            vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)));
                    cmd.copyBufferToImage(glyphStagingBuf.get(), fontTexture->image, vk::ImageLayout::eTransferDstOptimal, copies);
                    cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader,
                        {}, {}, {}, vk::ImageMemoryBarrier(
                            vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                            vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored, fontTexture->image,
                            vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)));
                }
                glyphStagingUsed = batch.reserved_end();
            }
            for(const auto& entry : pending) {
                atlas->glyphs.emplace(entry.key, entry.glyph);
                pendingGlyphs.erase(entry.key);
            }
        }
#else
        void stage_glyphs(rhi::CommandList&, std::string_view) {}
        void stage_glyphs(rhi::CommandList&) {}
#endif

        // Supply known UI strings before preload; their shaped glyphs share the single CPU atlas upload.
        void set_preload_texts(std::vector<std::string> texts) { preloadTexts = std::move(texts); }

        // Ordered optional faces; primary metrics and supported scripts keep their original face.
        // Configure once before preload. Language switches then reuse this atlas and shape cache.
        void set_fallback_fonts(std::vector<std::string> paths) {
            if(textureReady.valid()) throw std::logic_error("Set fallback fonts before font preload");
#ifndef AUROREENGINE_USE_HARFBUZZ
            if(!paths.empty()) throw std::runtime_error("Font fallback requires HarfBuzz shaping support");
#endif
            fallbackFonts = std::move(paths);
        }

        // Caller drains GPU work before replacing render-pass pipelines.
        // Keep the resident atlas, shaping cache and descriptors intact.
        void rebuild_pipelines(std::span<const rhi::PassRef> passes) {
            pipeline.prepare(passes);
        }

        std::shared_future<void> preload(resource_loader* loader,
            std::span<const rhi::PassRef> passes,
            FT_Library ft = nullptr,
            char32_t startChar = default_start_char, char32_t endChar = default_end_char,
            size_t maxCharacters = default_max_characters, size_t maxTexts = default_max_texts)
        {
            if(textureReady.valid()) textureReady.get();
#ifdef AUROREENGINE_USE_HARFBUZZ
            shapeCache.clear(); cachedGlyphCount=0; shapeClock=0;
            pendingGlyphs.clear();
            shapeHits=shapeMisses=shapeEvictions=0;
#endif
            this->maxCharacters = maxCharacters;
            this->maxTexts = maxTexts;
            const size_t requestedGlyphs = maxTexts * maxCharacters;
            this->maxGlyphs = maxGlyphsOverride > 0
                ? maxGlyphsOverride
                : std::min(requestedGlyphs, default_max_glyphs);

#ifdef AUROREENGINE_USE_HARFBUZZ
            const int width = atlasWidthOverride > 0 ? atlasWidthOverride : 2048;
            const int height = atlasHeightOverride > 0 ? atlasHeightOverride : 2048;
            shaper = std::make_unique<detail::font_shaper>(fontName, fontSize, fallbackFonts);
            const auto primaryFace = shaper->face(0);
            fontLineMetrics = {
                static_cast<float>(primaryFace->size->metrics.ascender) / (64.0f * std::max(fontSize,1)),
                -static_cast<float>(primaryFace->size->metrics.descender) / (64.0f * std::max(fontSize,1))
            };
            lineHeight = shaper->line_height();
            baselinePx = shaper->baseline();
            atlas = std::make_shared<GlyphAtlas>();
            atlas->width = width; atlas->height = height;
            retiredGlyphStaging.clear();
            glyphStagingMap.reset(); glyphStagingAlloc.reset(); glyphStagingBuf.reset();
            glyphStagingSize = glyphStagingUsed = 0;
            fontTexture = std::make_unique<texture>(device, allocator, width, height,
                vk::ImageUsageFlagBits::eSampled, vk::Format::eR8G8B8A8Unorm);
            // Separate FT/HB objects on the loader thread. The callback owns all its
            // CPU state and never touches a renderer that might be being destroyed.
            auto uploadShaper = std::make_shared<detail::font_shaper>(fontName, fontSize, fallbackFonts);
            const bool preloadOnly = !preloadTexts.empty() && (atlasWidthOverride > 0 || atlasHeightOverride > 0);
            textureReady = loader->loadTexture(fontTexture.get(),
                [atlasCapture = atlas, uploadShaper = std::move(uploadShaper), texts = preloadTexts, preloadOnly](uint8_t* p, size_t size) {
                auto& atlas = *atlasCapture;
                const size_t need = static_cast<size_t>(atlas.width) * atlas.height * 4;
                if(need > size) throw std::runtime_error("Font atlas staging too small");
                std::fill(p, p + need, 0x00);
                auto insert = [&](detail::font_shaper::glyph_id key) {
                    if(atlas.glyphs.contains(key)) return;
                    auto raster = rasterize_glyph(atlas, uploadShaper->face(detail::font_shaper::face_index(key)),
                                                  detail::font_shaper::glyph_index(key));
                    const auto& glyph = raster.glyph;
                    for(int y=0; y<glyph.bitmapSize.y; ++y)
                        std::memcpy(p + ((glyph.atlasPos.y+y)*atlas.width + glyph.atlasPos.x)*4,
                                    raster.pixels.data() + y*glyph.bitmapSize.x*4, glyph.bitmapSize.x*4);
                    atlas.glyphs.emplace(key, glyph);
                };
                // Bounded primary Latin bootstrap. Compact explicit-preload atlases
                // (e.g. wordmarks) only bake their requested strings + .notdef.
                insert(detail::font_shaper::glyph_key(0, 0));
                if(!preloadOnly) {
                    for(std::uint32_t cp=32; cp<=511; ++cp) {
                        const auto gid = FT_Get_Char_Index(uploadShaper->face(0), cp);
                        if(gid) insert(detail::font_shaper::glyph_key(0, gid));
                    }
                }
                for(const auto& text : texts)
                    for(const auto& glyph : uploadShaper->shape(text).glyphs) insert(glyph.key);
            });
#else
            std::unique_ptr<ft_library_wrapper> ftManager;
            FT_Library ftLib = nullptr;
            if(ft == nullptr) {
                ftManager = std::make_unique<ft_library_wrapper>();
                ftLib = ftManager->get();
            } else {
                ftLib = ft;
            }

            std::unique_ptr<ft_face_wrapper> ftFace = std::make_unique<ft_face_wrapper>(ftLib, fontName);
            if(FT_Set_Pixel_Sizes(ftFace->get(), 0, fontSize) != 0) {
                throw std::runtime_error("Failed to set font size");
            }
            fontLineMetrics = {
                static_cast<float>(ftFace->get()->size->metrics.ascender) / (64.0f * std::max(fontSize,1)),
                -static_cast<float>(ftFace->get()->size->metrics.descender) / (64.0f * std::max(fontSize,1))
            };
            unsigned int columns = std::ceil(std::sqrt(static_cast<double>(endChar - startChar + 1)));
            unsigned int rows = std::ceil(static_cast<double>(endChar - startChar + 1) / columns);

            // Determine maximum glyph tile size using rendered glyph bitmaps.
            // On some platforms FreeType does not populate bitmap width/rows
            // unless the glyph is rendered, which previously produced 0-sized
            // atlases and garbled text. Render each glyph once to get sizes.
            unsigned int maxWidth = 0;
            unsigned int maxHeight = 0;
            FT_Int baseline = 0;

            FT_Select_Charmap(ftFace->get(), ft_encoding_unicode);
            for(char32_t c=startChar; c<=endChar; c++) {
                FT_UInt glyph_index = FT_Get_Char_Index(ftFace->get(), c);
                FT_Int32 load_flags = FT_LOAD_DEFAULT;
                if(FT_Load_Glyph(ftFace->get(), glyph_index, load_flags) != 0) {
                    throw std::runtime_error("Failed to load glyph");
                }
                if(FT_Render_Glyph(ftFace->get()->glyph, FT_RENDER_MODE_NORMAL) != 0) {
                    throw std::runtime_error("Failed to render glyph");
                }
                FT_GlyphSlot slot = ftFace->get()->glyph;
                baseline = std::max(baseline, slot->bitmap_top);
                maxWidth = std::max(maxWidth, static_cast<unsigned int>(slot->bitmap.width));
                maxHeight = std::max(maxHeight, static_cast<unsigned int>(slot->bitmap.rows));
            }
            const auto metricHeight=maxHeight+4;
            maxWidth += 2*glyph_padding+2;
            maxHeight += 2*glyph_padding+2;

            long width = std::max(1u, columns * maxWidth);
            long height = std::max(1u, rows * maxHeight);
            spdlog::debug("Font texture will be {}x{} ({}x{})", width, height, columns, rows);

            char32_t ch = startChar;
            for(int r=0; r<rows; r++) {
                for(int c=0; c<columns; c++) {
                    if(ch > endChar) {
                        break;
                    }

                    FT_UInt glyph_index = FT_Get_Char_Index(ftFace->get(), ch);
                    FT_Int32 load_flags = FT_LOAD_DEFAULT;
                    if(FT_Load_Glyph(ftFace->get(), glyph_index, load_flags) != 0) {
                        throw std::runtime_error("Failed to load glyph");
                    }
                    if(FT_Render_Glyph(ftFace->get()->glyph, FT_RENDER_MODE_NORMAL) != 0) {
                        throw std::runtime_error("Failed to render glyph");
                    }
                    FT_GlyphSlot slot = ftFace->get()->glyph;
                    int tileX = c * maxWidth;
                    int tileY = r * maxHeight;
                    GlyphMetrics gm;
                    gm.bitmapSize = {slot->bitmap.width+2*glyph_padding, slot->bitmap.rows+2*glyph_padding};
                    gm.bearing = {slot->bitmap_left-glyph_padding, slot->bitmap_top+glyph_padding};
                    gm.advance = (slot->advance.x >> 6);
                    // top-left of the bitmap inside the tile
                    gm.atlasPos = {tileX, tileY};
                    glyphs.emplace(ch, gm);
                    ch++;
                }
            }
            lineHeight = static_cast<float>(metricHeight);
            baselinePx = baseline;
#endif

#ifndef AUROREENGINE_USE_HARFBUZZ
            struct guarantee_order {
#if __cpp_lib_move_only_function >= 202110L && __linux__
                std::unique_ptr<ft_library_wrapper> ftManager;
                std::unique_ptr<ft_face_wrapper> ftFace;
#else
                std::shared_ptr<ft_library_wrapper> ftManager;
                std::shared_ptr<ft_face_wrapper> ftFace;
#endif
            } go {
                .ftManager=std::move(ftManager), .ftFace=std::move(ftFace)
            };

            // Use UNORM to avoid sRGB gamma interaction on grayscale glyphs
            fontTexture = std::make_unique<texture>(device, allocator, width, height,
                vk::ImageUsageFlagBits::eSampled, vk::Format::eR8G8B8A8Unorm);
            textureReady = loader->loadTexture(fontTexture.get(),
                [
                    this, columns, rows, maxWidth, maxHeight, startChar, endChar, baseline, width,
                    go = std::move(go)
                ](uint8_t* p, size_t size)
                {
                    assert(sizeof(uint32_t)*rows*maxHeight*columns*maxWidth <= size);
                    auto* pixels = reinterpret_cast<uint32_t*>(p);

                    char32_t ch = startChar;
                    FT_Face ftFace = go.ftFace->get();
                    FT_Select_Charmap(ftFace, ft_encoding_unicode);
                    for(int r=0; r<rows; r++) {
                        for(int c=0; c<columns; c++) {
                            if(ch > endChar) {
                                break;
                            }

                            FT_UInt glyph_index = FT_Get_Char_Index(ftFace, ch);
                            FT_Int32 load_flags = FT_LOAD_DEFAULT;
                            if(FT_Load_Glyph(ftFace, glyph_index, load_flags) != 0) {
                                throw std::runtime_error("Failed to load glyph");
                            }
                            if(FT_Render_Glyph(ftFace->glyph, FT_RENDER_MODE_NORMAL) != 0) {
                                throw std::runtime_error("Failed to render glyph");
                            }
                            FT_GlyphSlot slot = ftFace->glyph;
                            FT_Bitmap bitmap = slot->bitmap;
                            const auto baked=bake_glyph(bitmap);
                            const int bw=bitmap.width+2*glyph_padding, bh=bitmap.rows+2*glyph_padding;
                            for(int yy=0;yy<bh;++yy)
                                std::memcpy(p+((r*maxHeight+yy)*width+c*maxWidth)*4,baked.data()+yy*bw*4,bw*4);
                            ch++;
                        }
                    }
                }
            );
#endif

            if(!pipeline) create_pipeline();
            pipeline.prepare(passes);
            return textureReady;
        }
        // Expose the font atlas for optional debugging (e.g., draw via image_renderer)
        const texture* get_atlas() const { return fontTexture.get(); }
        void renderText(rhi::CommandList& cmd, std::string_view text,
            float x, float y, float scale = 1.0f, glm::vec4 color = glm::vec4(1.0, 1.0, 1.0, 1.0),
            float shadow=0.0f, float glow=0.0f,glm::vec4 fade_bounds=glm::vec4(0),glm::vec4 fade_values=glm::vec4(1))
        {
            if(text.size() > maxGlyphs) {
                throw std::runtime_error("Too many characters");
            }
            if(textureReady.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
                return;
            }
            textureReady.get();

            int total_chars = 0;
            const float invLineHeight = 1.0f / lineHeight;
            {
                glyphScratch.resize(std::min(text.size() + 1, maxGlyphs));

#ifdef AUROREENGINE_USE_HARFBUZZ
                if(shaper) {
                    const auto& shaped=shape_text(text);
                    if(shaped.glyphs.size() > maxGlyphs)
                        throw std::runtime_error("Too many shaped glyphs");
                    glyphScratch.resize(shaped.glyphs.size());
                    // A render pass cannot upload atlas data. Defer an unseen run
                    // intact until stage_glyphs drains its queued glyphs next frame.
                    for(const auto& positioned : shaped.glyphs)
                        if(!atlas->glyphs.contains(positioned.glyph)) return;
                    float cx = 0.0f, cy = 0.0f;
                    for(const auto& positioned:shaped.glyphs) {
                        auto it = atlas->glyphs.find(positioned.glyph);
                        const HBGlyph& g = it->second;
                        float x0 = cx + positioned.x_offset + static_cast<float>(g.bearing.x) * invLineHeight;
                        float y0 = cy + positioned.y_offset + static_cast<float>(baselinePx - g.bearing.y) * invLineHeight;
                        glyphScratch[total_chars] = {
                            {x0, y0},
                            {static_cast<float>(g.atlasPos.x) * invLineHeight, static_cast<float>(g.atlasPos.y) * invLineHeight},
                            {static_cast<float>(g.bitmapSize.x) * invLineHeight, static_cast<float>(g.bitmapSize.y) * invLineHeight},
                            color
                        };
                        cx += positioned.advance;
                        total_chars++;
                    }
                } else
#endif
                {
                    float cx = 0; float cy = 0; std::mbstate_t mb{};
                    for(int i=0; i<static_cast<int>(text.size());) {
                        char32_t c{};
#if __linux__
                        int j = std::mbrtoc32(&c, text.data()+i, text.size()-i, &mb);
                        if(j < 0) { spdlog::error("Failed to convert character at {}", i); break; } else { i += j; }
#else
                        c = static_cast<char32_t>(text[i]); i++;
#endif
                        if(c == '\n') { cy += 1; cx = 0; continue; }
                        if(!glyphs.contains(c)) c = '?';
                        const GlyphMetrics& g = glyphs.at(c);
                        float x0 = cx + static_cast<float>(g.bearing.x) * invLineHeight;
                        float y0 = cy + static_cast<float>(baselinePx - g.bearing.y) * invLineHeight;
                        glyphScratch[total_chars] = {
                            {x0, y0},
                            {static_cast<float>(g.atlasPos.x) * invLineHeight, static_cast<float>(g.atlasPos.y) * invLineHeight},
                            {static_cast<float>(g.bitmapSize.x) * invLineHeight, static_cast<float>(g.bitmapSize.y) * invLineHeight},
                            color
                        };
                        cx += static_cast<float>(g.advance) * invLineHeight;
                        total_chars++;
                    }
                }
            }
            if(total_chars == 0) {
                return;
            }

            {
                // Position the text run using the provided (x,y) in normalized space
                glm::vec2 pos = glm::vec2(x, y)*2.0f - glm::vec2(1.0f);

                TextUniform uni{};
                glm::mat4 matrix = glm::mat4(1.0f);
                matrix = glm::translate(matrix, glm::vec3(pos, 0.0f));
                matrix = glm::scale(matrix, glm::vec3(scale/aspectRatio, scale, 1.0f));
                uni.matrix = matrix;
                uni.effects={shadow,glow,0.0f,1.4f/static_cast<float>(fontTexture->height)};
                uni.fade_bounds=fade_bounds;uni.fade_values=fade_values;
                uni.textureSize = {
                    static_cast<float>(fontTexture->width) * invLineHeight,
                    static_cast<float>(fontTexture->height) * invLineHeight
                };
                cmd.bind_pipeline(pipeline);
                cmd.bind_uniform_data(0, uni);
            }
            cmd.bind_texture(1, rhi::texture_ref(*fontTexture), sampler);
            cmd.bind_vertex_data(0, glyphScratch.data(), static_cast<std::size_t>(total_chars) * sizeof(VertexCharacter));
            cmd.draw(4, static_cast<uint32_t>(total_chars));
        }
        float emScale() const noexcept { return 2.0f*lineHeight/std::max(fontSize,1); }
        float baselineEm() const noexcept { return static_cast<float>(baselinePx)/std::max(fontSize,1); }
        glm::vec2 lineMetricsEm() const noexcept { return fontLineMetrics; }
        glm::vec2 measureText(std::string_view text, float scale = 1.0f) {
            float width = 0;
#ifdef AUROREENGINE_USE_HARFBUZZ
            if(shaper) {
                // Measurement and every shadow/glow draw share the same shaped
                // glyph run. Scale, position and colour do not affect shaping.
                width=shape_text(text).advance;
                return glm::vec2{width*scale/aspectRatio, scale};
            }
#endif
            for(char i : text)
            {
                if(i == '\n') continue;
                auto it = glyphs.find(static_cast<char32_t>(i));
                if(it == glyphs.end()) continue;
                const GlyphMetrics& m = (*it).second;
                width += static_cast<float>(m.advance)/lineHeight;
            }
            return glm::vec2{width*scale/aspectRatio, scale};
        }


    private:
        static vk::DeviceSize aligned_size(vk::DeviceSize size, vk::DeviceSize alignment) {
            if(alignment <= 1) {
                return size;
            }
            return ((size + alignment - 1) / alignment) * alignment;
        }

        void create_pipeline() {
            // Clamp to edge to avoid bleeding between glyph tiles.
            sampler = rhiDevice->create_sampler({.mag_filter = rhi::Filter::Linear, .min_filter = rhi::Filter::Linear,
                .mipmap_mode = rhi::MipmapMode::Linear, .address_u = rhi::AddressMode::ClampToEdge,
                .address_v = rhi::AddressMode::ClampToEdge, .address_w = rhi::AddressMode::ClampToEdge,
                .max_anisotropy = 0.0F, .min_lod = 0.0F, .max_lod = 0.0F});
            pipeline = rhiDevice->create_pipeline({
                .vertex = shaders::font_renderer::vert(),
                .fragment = shaders::font_renderer::frag(),
                .vertex_bindings = {{.binding = 0, .stride = sizeof(VertexCharacter), .per_instance = true}},
                .vertex_attributes = {
                    {.location = 0, .format = rhi::VertexFormat::Float2, .offset = offsetof(VertexCharacter, position)},
                    {.location = 1, .format = rhi::VertexFormat::Float2, .offset = offsetof(VertexCharacter, texCoord)},
                    {.location = 2, .format = rhi::VertexFormat::Float2, .offset = offsetof(VertexCharacter, size)},
                    {.location = 3, .format = rhi::VertexFormat::Float4, .offset = offsetof(VertexCharacter, color)},
                },
                .bindings = {{.binding = 0, .type = rhi::BindingType::UniformBuffer, .stages = rhi::kGraphicsStages},
                             {.binding = 1, .type = rhi::BindingType::Texture, .stages = rhi::ShaderStage::Fragment}},
                .topology = rhi::Topology::TriangleStrip,
                .blend = rhi::BlendState::alpha(),
                .debug_name = "Font Renderer Pipeline",
            });
        }

#ifdef AUROREENGINE_USE_HARFBUZZ
        struct HBGlyph {
            glm::ivec2 atlasPos;
            glm::ivec2 bitmapSize;
            glm::ivec2 bearing;
            int advance;
        };
        struct GlyphAtlas {
            int width{}, height{}, packX{}, packY{}, packShelfH{};
            std::unordered_map<detail::font_shaper::glyph_id, HBGlyph> glyphs;
        };
        struct RasterizedGlyph { HBGlyph glyph; std::vector<uint8_t> pixels; };
        static RasterizedGlyph rasterize_glyph(GlyphAtlas& atlas, FT_Face face, FT_UInt gid) {
            if(FT_Load_Glyph(face, gid, FT_LOAD_DEFAULT) != 0 ||
               FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL) != 0)
                throw std::runtime_error("Failed to rasterize font glyph");
            const auto slot = face->glyph;
            const auto bitmap = slot->bitmap;
            if(!bitmap.width || !bitmap.rows)
                return {{ {atlas.packX, atlas.packY}, {0,0}, {slot->bitmap_left, slot->bitmap_top}, int(slot->advance.x >> 6) }, {}};
            const int width = bitmap.width + 2*glyph_padding, height = bitmap.rows + 2*glyph_padding;
            if(width > atlas.width) throw std::runtime_error("Font glyph exceeds atlas width");
            if(atlas.packX + width > atlas.width) {
                atlas.packX = 0; atlas.packY += atlas.packShelfH; atlas.packShelfH = 0;
            }
            if(atlas.packY + height > atlas.height)
                throw std::runtime_error("Font atlas cannot fit the requested UI glyphs; preload a bounded text set");
            RasterizedGlyph result{
                { {atlas.packX, atlas.packY}, {width, height},
                  {slot->bitmap_left-glyph_padding, slot->bitmap_top+glyph_padding}, int(slot->advance.x >> 6) },
                bake_glyph(bitmap)};
            atlas.packX += width + 1;
            atlas.packShelfH = std::max(atlas.packShelfH, height + 1);
            return result;
        }
#endif
        rhi::Device* rhiDevice;
        // Loader textures and atlas staging are still Vulkan objects.
        vk::Device device;
        vma::Allocator allocator;
        std::string fontName;
        std::vector<std::string> preloadTexts;
        std::vector<std::string> fallbackFonts;
        int fontSize;


#ifdef AUROREENGINE_USE_HARFBUZZ
        struct PositionedGlyph { detail::font_shaper::glyph_id glyph; float x_offset,y_offset,advance; };
        struct ShapedRun { std::vector<PositionedGlyph> glyphs; float advance{}; std::uint64_t used{}; };
        struct TextHash {
            using is_transparent=void;
            std::size_t operator()(std::string_view text) const { return std::hash<std::string_view>{}(text); }
        };
        std::unordered_map<std::string,ShapedRun,TextHash,std::equal_to<>> shapeCache;
        ShapedRun scratchShape;
        std::size_t cachedGlyphCount{};
        std::uint64_t shapeClock{},shapeHits{},shapeMisses{},shapeEvictions{};
        static constexpr std::size_t maxCachedRuns=512,maxCachedGlyphs=65536;
        void queue_missing_glyphs(const ShapedRun& run) {
            if(!textureReady.valid() || textureReady.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            textureReady.get();
            for(const auto& glyph : run.glyphs) {
                if(atlas->glyphs.contains(glyph.glyph)) continue;
                if(pendingGlyphs.size() >= maxCachedGlyphs && !pendingGlyphs.contains(glyph.glyph))
                    throw std::runtime_error("Font pending glyph capacity exhausted");
                pendingGlyphs.insert(glyph.glyph);
            }
        }
        const ShapedRun& shape_text(std::string_view text) {
            if(auto cached=shapeCache.find(text);cached!=shapeCache.end()) {
                ++shapeHits;cached->second.used=++shapeClock;
                queue_missing_glyphs(cached->second); return cached->second;
            }
            ++shapeMisses;
            const auto shaped = shaper->shape(text);
            const auto count = shaped.glyphs.size();
            ShapedRun run; run.glyphs.reserve(count); run.used = ++shapeClock;
            for(const auto& glyph : shaped.glyphs) {
                const float advance = glyph.advance / lineHeight;
                run.glyphs.push_back({glyph.key, glyph.x_offset / lineHeight, glyph.y_offset / lineHeight, advance});
                run.advance += advance;
            }
            queue_missing_glyphs(run);
            if(count>maxCachedGlyphs || text.size()>16384) { scratchShape=std::move(run);return scratchShape; }
            while(!shapeCache.empty() && (shapeCache.size()>=maxCachedRuns || cachedGlyphCount+count>maxCachedGlyphs)) {
                auto oldest=std::min_element(shapeCache.begin(),shapeCache.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});
                cachedGlyphCount-=oldest->second.glyphs.size();shapeCache.erase(oldest);++shapeEvictions;
            }
            auto entry=shapeCache.emplace(std::string(text),std::move(run)).first;
            cachedGlyphCount+=entry->second.glyphs.size();return entry->second;
        }
        std::unique_ptr<detail::font_shaper> shaper;
        std::shared_ptr<GlyphAtlas> atlas;
        std::unordered_set<detail::font_shaper::glyph_id> pendingGlyphs;
        struct GlyphStagingChunk {
            // Destruction order: unmap, destroy buffer, then free allocation.
            vma::UniqueAllocation alloc;
            vma::UniqueBuffer buffer;
            std::unique_ptr<vma::MemoryMapping> map;
        };
        std::vector<GlyphStagingChunk> retiredGlyphStaging;
        vma::UniqueAllocation glyphStagingAlloc;
        vma::UniqueBuffer glyphStagingBuf;
        std::unique_ptr<vma::MemoryMapping> glyphStagingMap;
        vk::DeviceSize glyphStagingSize{}, glyphStagingUsed{};
#endif

        int atlasWidthOverride{};
        int atlasHeightOverride{};
        size_t maxGlyphsOverride{};
        size_t maxGlyphs{};

        struct GlyphMetrics {
            glm::ivec2 atlasPos;     // top-left in atlas (pixels)
            glm::ivec2 bitmapSize;   // width/height of bitmap (pixels)
            glm::ivec2 bearing;      // bitmap_left, bitmap_top (pixels)
            int advance;             // advance.x (pixels)
        };
        std::unordered_map<char32_t, GlyphMetrics> glyphs;
        size_t maxCharacters{};
        size_t maxTexts{};
        float lineHeight{};
        int baselinePx{};
        glm::vec2 fontLineMetrics{};

        struct VertexCharacter {
            glm::vec2 position;
            glm::vec2 texCoord;
            glm::vec2 size;
            glm::vec4 color;
        };
        struct TextUniform {
            glm::mat4 matrix;
            glm::vec2 textureSize;
            glm::vec2 _pad; // std140 padding to 16-byte multiple
            glm::vec4 effects;
            glm::vec4 fade_bounds;
            glm::vec4 fade_values;
        };
        std::vector<VertexCharacter> glyphScratch;

        double aspectRatio;

        std::unique_ptr<texture> fontTexture;
        std::shared_future<void> textureReady;
        rhi::Sampler sampler;
        rhi::Pipeline pipeline;
};

}
