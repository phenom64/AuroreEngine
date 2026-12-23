/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <cstdint>
#include <future>
#include <vector>

export module auroreengine:phase;

import :resource_loader;
import :rhi;

#if !defined(AUROREENGINE_BACKEND_GLES32)
import vulkan_hpp;
import vma;
#endif

namespace auroreengine {

export class window;

export class phase
{
    public:
        phase(window*);
        virtual ~phase() {}

        virtual void preload() {
#if !defined(AUROREENGINE_BACKEND_GLES32)
            pool = device.createCommandPoolUnique(vk::CommandPoolCreateInfo(vk::CommandPoolCreateFlagBits::eResetCommandBuffer, graphicsFamily));
#endif
        }
#if !defined(AUROREENGINE_BACKEND_GLES32)
        virtual void prepare(std::vector<vk::Image> swapchainImages, std::vector<vk::ImageView> swapchainViews) {
            // The caller must drain submissions before replacing presentation
            // targets. Reuse the batch when possible and release retired batches
            // before allocating for a different target count.
            const auto imageCount = swapchainImages.size();
            if (commandBuffers.size() == imageCount) {
                if (!commandBuffers.empty()) {
                    device.resetCommandPool(pool.get(), vk::CommandPoolResetFlagBits::eReleaseResources);
                }
                prepare_frames(static_cast<std::uint32_t>(imageCount));
                return;
            }
            if (!commandBuffers.empty()) {
                device.freeCommandBuffers(pool.get(), commandBuffers);
                commandBuffers.clear();
            }
            if (imageCount != 0) {
                commandBuffers = device.allocateCommandBuffers(vk::CommandBufferAllocateInfo(pool.get(), vk::CommandBufferLevel::ePrimary, imageCount));
            }
            prepare_frames(static_cast<std::uint32_t>(imageCount));
        }
#endif
        // Backend-neutral alternative to prepare(): called by it after the
        // command lists are ready, for `image_count` presentation images.
        virtual void prepare_frames(std::uint32_t image_count) {}
        virtual void init() {}
        // Main-thread lifecycle work after input and before frame throttling or
        // minimized-window rendering is skipped. Do not record GPU commands here.
        virtual void after_events() {}
#if !defined(AUROREENGINE_BACKEND_GLES32)
        // Default: records render_frame() into the slot's command list and
        // submits it against the presentation semaphores.
        virtual void render(int frame, vk::Semaphore imageAvailable, vk::Semaphore renderFinished, vk::Fence fence);
#endif
        // Record one frame; `frame` is the presentation image and slot index.
        virtual void render_frame(rhi::CommandList& commands, std::uint32_t frame) {}

        void waitLoad() {
            for(auto& f : loadingFutures)
            {
                f.get();
            }
        }
        bool ready() const {
            for(auto& f : loadingFutures)
            {
                if(f.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                {
                    return false;
                }
            }
            return true;
        }
        std::pair<unsigned int, unsigned int> get_progress() const {
            unsigned int total = loadingFutures.size();
            unsigned int done = 0;
            for(auto& f : loadingFutures)
            {
                if(f.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
                {
                    done++;
                }
            }
            return {done, total};
        }
        void add_task(std::shared_future<void> f) {
            loadingFutures.push_back(f);
        }
    protected:
        window* win;
        resource_loader* loader;

#if !defined(AUROREENGINE_BACKEND_GLES32)
        vk::Instance instance;
        vk::Device device;
        vma::Allocator allocator;

        uint32_t graphicsFamily;
        vk::Queue graphicsQueue;
#endif

        std::vector<std::shared_future<void>> loadingFutures;

#if !defined(AUROREENGINE_BACKEND_GLES32)
        // Managed resources
        vk::UniqueCommandPool pool;
        std::vector<vk::CommandBuffer> commandBuffers;
#endif

        // The presentation images as a render target (see rhi::PresentTarget).
        rhi::PresentTarget create_present_target(rhi::PresentTargetDesc desc, rhi::PresentTarget* reuse = nullptr) const;

#if !defined(AUROREENGINE_BACKEND_GLES32)
        // Externally synchronize submissions shared with resource-loader workers.
        void submit_graphics(const vk::SubmitInfo& info, vk::Fence fence = {});

        // Utility functions
        std::vector<vk::UniqueFramebuffer> createFramebuffers(vk::RenderPass renderPass, const std::vector<vk::ImageView>& swapchainViews, vk::Extent2D extent) const {
            std::vector<vk::UniqueFramebuffer> framebuffers;
            for(auto& view : swapchainViews) {
                vk::FramebufferCreateInfo framebufferInfo({}, renderPass, 1, &view, extent.width, extent.height, 1);
                framebuffers.push_back(device.createFramebufferUnique(framebufferInfo));
            }
            return framebuffers;
        }
        std::vector<vk::UniqueFramebuffer> createFramebuffers(vk::RenderPass renderPass, const std::vector<vk::ImageView>& swapchainViews) const;
        std::vector<vk::UniqueFramebuffer> createFramebuffers(vk::RenderPass renderPass) const;
#endif
};

}
