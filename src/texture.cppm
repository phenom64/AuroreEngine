/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#if defined(AUROREENGINE_BACKEND_GLES32)
#include "rhi/gles_loader.hpp"
#endif

export module auroreengine:texture;

import :debug;
import :rhi.types;
import :utils;

#if !defined(AUROREENGINE_BACKEND_GLES32)
import vulkan_hpp;
import vma;
#endif

import spdlog;

namespace auroreengine {

export enum class texture_encoding { srgb, linear };

#if !defined(AUROREENGINE_BACKEND_GLES32)
export struct texture
{
    texture(vk::Device device, vma::Allocator allocator, int width, int height,
        vk::ImageUsageFlags usage = vk::ImageUsageFlagBits::eSampled,
        vk::Format format = vk::Format::eR8G8B8A8Srgb,
        vk::SampleCountFlagBits sampleCount = vk::SampleCountFlagBits::e1,
        bool transfer = true, vk::ImageAspectFlags aspects = vk::ImageAspectFlagBits::eColor)
        : device(device), allocator(allocator), width(width), height(height)
    {
        vk::ImageCreateInfo image_info({}, vk::ImageType::e2D, format,
            {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1}, 1, 1,
            sampleCount, vk::ImageTiling::eOptimal,
            usage | (transfer?vk::ImageUsageFlagBits::eTransferDst:vk::ImageUsageFlagBits{}),
            vk::SharingMode::eExclusive);
        const bool needs_format_aliasing =
            static_cast<bool>(usage & (vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eStorage));
        if(needs_format_aliasing && aspects==vk::ImageAspectFlagBits::eColor && (format==vk::Format::eR8G8B8A8Unorm||format==vk::Format::eR8G8B8A8Srgb||format==vk::Format::eB8G8R8A8Unorm||format==vk::Format::eB8G8R8A8Srgb)) image_info.flags|=vk::ImageCreateFlagBits::eMutableFormat;
        vma::AllocationCreateInfo alloc_info({}, vma::MemoryUsage::eGpuOnly);
        std::tie(image, allocation) = allocator.createImage(image_info, alloc_info);

        view_info = vk::ImageViewCreateInfo({}, image, vk::ImageViewType::e2D, format,
        vk::ComponentMapping(), vk::ImageSubresourceRange(aspects, 0, 1, 0, 1));
        imageView = device.createImageViewUnique(view_info);
    }

    texture(vk::Device device, vma::Allocator allocator, vk::Extent2D extent,
        vk::ImageUsageFlags usage = vk::ImageUsageFlagBits::eSampled,
        vk::Format format = vk::Format::eR8G8B8A8Srgb,
        vk::SampleCountFlagBits sampleCount = vk::SampleCountFlagBits::e1,
        bool transfer = true, vk::ImageAspectFlags aspects = vk::ImageAspectFlagBits::eColor)
        : texture(device, allocator, extent.width, extent.height, usage, format, sampleCount, transfer, aspects) {}

    texture(vk::Device device, vma::Allocator allocator,
        vk::ImageUsageFlags usage = vk::ImageUsageFlagBits::eSampled,
        vk::Format format = vk::Format::eR8G8B8A8Srgb,
        vk::SampleCountFlagBits sampleCount = vk::SampleCountFlagBits::e1,
        bool transfer = true, vk::ImageAspectFlags aspects = vk::ImageAspectFlagBits::eColor)
        : device(device), allocator(allocator)
    {
        image_info = vk::ImageCreateInfo({}, vk::ImageType::e2D, format,
            {0, 0, 1}, 1, 1,
            sampleCount, vk::ImageTiling::eOptimal,
            usage | (transfer?vk::ImageUsageFlagBits::eTransferDst:vk::ImageUsageFlagBits{}),
            vk::SharingMode::eExclusive);
        view_info = vk::ImageViewCreateInfo({}, image, vk::ImageViewType::e2D, format,
            vk::ComponentMapping(), vk::ImageSubresourceRange(aspects, 0, 1, 0, 1));
    }

    vk::UniqueImageView create_view(vk::Format format) const {
        auto info=view_info;info.format=format;return device.createImageViewUnique(info);
    }
    texture(texture&) = delete;
    texture(texture&& other)
        : device(other.device), allocator(other.allocator), image(other.image), allocation(other.allocation),
        width(other.width), height(other.height), imageView(std::move(other.imageView)),
        image_info(other.image_info), view_info(other.view_info)
    {
        other.image = nullptr;
        other.allocation = nullptr;
        other.width = 0;
        other.height = 0;
    }

    ~texture() {
        loading_state s = state->exchange(loading_state::destroyed, std::memory_order_acq_rel);
        if(s == loading_state::loading) {
            spdlog::debug("Waiting for texture upload to complete");
            state->wait(loading_state::destroyed, std::memory_order_acquire);
        }

        imageView.reset();
        if(image && allocation) {
            allocator.destroyImage(image, allocation);
        }
    }

    void create_image(int width, int height) {
        if(imageView)
            return;

        this->width = width;
        this->height = height;
        image_info.extent = vk::Extent3D{static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};

        vma::AllocationCreateInfo alloc_info({}, vma::MemoryUsage::eGpuOnly);
        std::tie(image, allocation) = allocator.createImage(image_info, alloc_info);

        view_info.image = image;
        imageView = device.createImageViewUnique(view_info);
    }
    void name(std::string name) {
        debugName(device, image, name+" Image");
        debugName(device, imageView.get(), name+" Image View");
    }
    vk::Format format() const { return view_info.format; }
    double aspectRatio() {
        return static_cast<double>(width)/height;
    }

    vk::Device device;
    vma::Allocator allocator;

    vk::Image image;
    vma::Allocation allocation;

    int width;
    int height;

    vk::UniqueImageView imageView;
    std::atomic_bool loaded = false;

    private:
    vk::ImageCreateInfo image_info;
    vk::ImageViewCreateInfo view_info;

    std::shared_ptr<std::atomic<loading_state>> state = std::make_shared<std::atomic<loading_state>>(loading_state::none);
    friend class resource_loader;
};
#else
export struct texture
{
    explicit texture(texture_encoding encoding = texture_encoding::srgb)
        : encoding(encoding) {}

    texture(int width, int height, texture_encoding encoding = texture_encoding::srgb)
        : width(width), height(height), encoding(encoding) {}

    texture(const texture&) = delete;
    texture& operator=(const texture&) = delete;
    texture(texture&& other) noexcept
        : width(std::exchange(other.width, 0)),
          height(std::exchange(other.height, 0)),
          encoding(other.encoding),
          gl_tex(std::exchange(other.gl_tex, 0u)),
          debug_name(std::move(other.debug_name)),
          loaded(other.loaded.load(std::memory_order_acquire)),
          state(std::move(other.state))
    {
        std::scoped_lock lock(other.upload_mutex);
        pending_pixels = std::move(other.pending_pixels);
    }

    ~texture() {
        if(state) {
            loading_state s = state->exchange(loading_state::destroyed, std::memory_order_acq_rel);
            if(s == loading_state::loading) {
                spdlog::debug("Waiting for texture upload to complete");
                state->wait(loading_state::destroyed, std::memory_order_acquire);
            }
        }
        if(gl_tex) {
            gles::defer_delete_texture(gl_tex);
            gl_tex = 0;
        }
    }

    void create_image(int w, int h) {
        if(width > 0 && height > 0) return;
        width = w;
        height = h;
    }

    void stage_pixels(std::vector<std::uint8_t>&& rgba) {
        std::scoped_lock lock(upload_mutex);
        pending_pixels = std::move(rgba);
    }

    // Must be called on the GL thread before sampling or partial uploads.
    // Uses texture unit 15 so shader units 0..14 remain untouched.
    std::uint32_t ensure_gl_uploaded() const {
        auto& g = gles::gl();
        if(!gl_tex && width > 0 && height > 0) {
            g.ActiveTexture(gles::kTexture0 + 15);
            g.GenTextures(1, &gl_tex);
            g.BindTexture(gles::kTexture2d, gl_tex);
            const auto internal = encoding == texture_encoding::linear ? gles::kRgba8 : gles::kSrgb8Alpha8;
            g.TexStorage2D(gles::kTexture2d, 1, internal, width, height);
            g.TexParameteri(gles::kTexture2d, gles::kTextureMinFilter, gles::kLinear);
            g.TexParameteri(gles::kTexture2d, gles::kTextureMagFilter, gles::kLinear);
            g.TexParameteri(gles::kTexture2d, gles::kTextureWrapS, gles::kClampToEdge);
            g.TexParameteri(gles::kTexture2d, gles::kTextureWrapT, gles::kClampToEdge);
            if(!debug_name.empty()) gles::set_object_label(gles::kObjectTexture, gl_tex, debug_name);
        }
        std::vector<std::uint8_t> pixels;
        {
            std::scoped_lock lock(upload_mutex);
            if(!pending_pixels.empty()) pixels.swap(pending_pixels);
        }
        if(!pixels.empty() && gl_tex && width > 0 && height > 0) {
            g.ActiveTexture(gles::kTexture0 + 15);
            g.BindTexture(gles::kTexture2d, gl_tex);
            g.PixelStorei(gles::kUnpackAlignment, 1);
            g.PixelStorei(gles::kUnpackRowLength, 0);
            g.TexSubImage2D(gles::kTexture2d, 0, 0, 0, width, height, gles::kRgba, gles::kUnsignedByte, pixels.data());
        }
        return gl_tex;
    }

    void name(std::string n) {
        debug_name = std::move(n);
        if(gl_tex) gles::set_object_label(gles::kObjectTexture, gl_tex, debug_name);
    }
    [[nodiscard]] rhi::PixelFormat pixel_format() const noexcept {
        return encoding == texture_encoding::linear ? rhi::PixelFormat::RGBA8Unorm : rhi::PixelFormat::RGBA8Srgb;
    }
    double aspectRatio() const {
        return height > 0 ? static_cast<double>(width) / height : 1.0;
    }

    int width{0};
    int height{0};
    texture_encoding encoding{texture_encoding::srgb};
    mutable std::uint32_t gl_tex{0};
    std::string debug_name{};
    std::atomic_bool loaded{false};

private:
    mutable std::mutex upload_mutex{};
    mutable std::vector<std::uint8_t> pending_pixels{};
    std::shared_ptr<std::atomic<loading_state>> state = std::make_shared<std::atomic<loading_state>>(loading_state::none);
    friend class resource_loader;
};
#endif

}
