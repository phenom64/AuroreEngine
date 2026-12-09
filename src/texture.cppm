/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

export module auroreengine:texture;

import :debug;
import :utils;

import vulkan_hpp;
import vma;

import spdlog;

namespace auroreengine {

export enum class texture_encoding { srgb, linear };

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

}
