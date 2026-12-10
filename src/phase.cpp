/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <cstdint>
#include <vector>

module auroreengine;

import :window;
import :phase;
import :rhi;

#if !defined(AUROREENGINE_BACKEND_GLES32)
import vulkan_hpp;
#endif

namespace auroreengine {

#if !defined(AUROREENGINE_BACKEND_GLES32)
phase::phase(window* window) :
    win(window), loader(window->loader.get()),
    instance(window->instance.get()), device(window->device.get()),
    allocator(window->allocator),
    graphicsQueue(window->graphicsQueue), graphicsFamily(window->queueFamilyIndices.graphicsFamily.value())
{

}

void phase::render(int frame, vk::Semaphore imageAvailable, vk::Semaphore renderFinished, vk::Fence fence) {
    const auto commandBuffer = commandBuffers.at(static_cast<std::size_t>(frame));
    commandBuffer.begin(vk::CommandBufferBeginInfo());
    {
        auto commands = rhi::interop::wrap_commands(win->rhi(), commandBuffer);
        render_frame(commands, static_cast<std::uint32_t>(frame));
    }
    commandBuffer.end();
    const vk::PipelineStageFlags waitFlags = vk::PipelineStageFlagBits::eColorAttachmentOutput;
    submit_graphics(vk::SubmitInfo(imageAvailable, waitFlags, commandBuffer, renderFinished), fence);
}

rhi::PresentTarget phase::create_present_target(rhi::PresentTargetDesc desc, rhi::PresentTarget* reuse) const {
    return rhi::interop::create_present_target(win->rhi(), win->swapchainImageViewsRaw, win->swapchainFormat.format,
        win->swapchainExtent, win->swapchainFinalLayout, std::move(desc), reuse);
}

void phase::submit_graphics(const vk::SubmitInfo& info, vk::Fence fence) {
    win->submitGraphics(info, fence);
}

std::vector<vk::UniqueFramebuffer> phase::createFramebuffers(vk::RenderPass renderPass, const std::vector<vk::ImageView>& swapchainViews) const {
    return createFramebuffers(renderPass, swapchainViews, win->swapchainExtent);
}
std::vector<vk::UniqueFramebuffer> phase::createFramebuffers(vk::RenderPass renderPass) const {
    return createFramebuffers(renderPass, win->swapchainImageViewsRaw, win->swapchainExtent);
}
#else
phase::phase(window* window) : win(window), loader(window->loader.get()) {}

rhi::PresentTarget phase::create_present_target(rhi::PresentTargetDesc desc, rhi::PresentTarget* reuse) const {
    return win->make_present_target(std::move(desc), reuse);
}
#endif

}
