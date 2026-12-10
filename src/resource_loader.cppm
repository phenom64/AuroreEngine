/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <algorithm>
#include <cstdint>
#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <span>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>
#include <version>

export module auroreengine:resource_loader;

import :texture;
import :model;
import :utils;

import spdlog;
#if !defined(AUROREENGINE_BACKEND_GLES32)
import vulkan_hpp;
import vma;
#endif

namespace auroreengine {

class texture;
class model;

enum class LoadType
{
    Texture,
    Image,
    Buffer,
    Model
};

#if __cpp_lib_move_only_function >= 202110L && __linux__
export using LoaderFunction = std::move_only_function<void(uint8_t*, size_t)>;
#else
export using LoaderFunction = std::function<void(uint8_t*, size_t)>;
#endif
export struct LoadDataView {
    std::span<const uint8_t> data;
    std::string type;

    LoadDataView(std::span<const uint8_t> data, std::string_view type = "") : data(data), type(type) {}
};
// Decoded RGBA8 pixels, rows packed.
export struct decoded_image {
    int width{}, height{};
    std::vector<std::uint8_t> rgba;
};
// Decodes an encoded image (JPEG, PNG, ...) at no more than max_edge pixels
// on its longer side (0: full size). Returning nothing falls back to the
// built-in decoder, which then downsamples. Called on loader threads.
export using image_decoder = std::function<std::optional<decoded_image>(std::span<const std::uint8_t> bytes, std::uint32_t max_edge)>;

struct LoadTask
{
    LoadType type;
    std::variant<std::filesystem::path, LoaderFunction, LoadDataView> src;
#if !defined(AUROREENGINE_BACKEND_GLES32)
    std::variant<texture*, abstract_model*, vk::Image, vk::Buffer> dst;
#else
    std::variant<texture*, abstract_model*> dst;
#endif
    std::promise<void> promise;

    std::shared_ptr<std::atomic<loading_state>> state = {};
    // Longer-edge cap for decoded images (0: none) and the decoder in effect
    // when the load was queued.
    std::uint32_t max_edge = 0;
    std::shared_ptr<const image_decoder> decoder = {};

    std::string source_name() const;
};

#if !defined(AUROREENGINE_BACKEND_GLES32)
bool load_model(
    int index, LoadTask& task,
    vk::Device device, vma::Allocator allocator, vma::Allocation allocation,
    vk::CommandBuffer commandBuffer,
    size_t stagingSize, vk::Buffer stagingBuffer);
bool load_texture(
    int index, LoadTask& task, std::mutex& lock,
    vk::Device device, vma::Allocator allocator, vma::Allocation allocation,
    vk::CommandBuffer commandBuffer,
    uint8_t* decodeBuffer, size_t stagingSize, vk::Buffer stagingBuffer,
    std::shared_ptr<void>& stagingOwner);
#else
bool load_texture_gles(int index, LoadTask& task, std::mutex& lock, std::uint32_t max_texture_size);
#endif

export class resource_loader
{
    public:
#if !defined(AUROREENGINE_BACKEND_GLES32)
        resource_loader(vk::Device device, vma::Allocator allocator,
            uint32_t transferFamily, uint32_t graphicsFamily,
            std::vector<vk::Queue> queues,
            std::recursive_mutex& queueLock) : device(device), allocator(allocator), transferFamily(transferFamily), graphicsFamily(graphicsFamily), queueLock(queueLock)
        {
            int index = 0;
            for(auto& queue : queues)
            {
                threads.emplace_back(&resource_loader::loadThread, this, index, queue);
                index++;
            }
        }
#else
        explicit resource_loader(std::uint32_t maxTextureSize = 4096, unsigned int workerCount = 2)
            : maxTextureSize(std::max<std::uint32_t>(maxTextureSize, 64))
        {
            for(unsigned int i = 0; i < std::max(1u, workerCount); ++i)
                threads.emplace_back(&resource_loader::loadThreadGles, this, static_cast<int>(i));
        }
#endif

        ~resource_loader() {
            {
                std::scoped_lock<std::mutex> l(lock);
                quit = true;
                while(!tasks.empty()) {
                    auto task = std::move(tasks.front());
                    tasks.pop();
                    task.state->store(loading_state::loaded,
                                      std::memory_order_release);
                    task.state->notify_all();
                    try {
                        task.promise.set_exception(std::make_exception_ptr(
                            std::runtime_error(
                                "Resource load cancelled during shutdown: " +
                                task.source_name())));
                    } catch(...) {
                    }
                }
            }
            cv.notify_all();
            idleCv.notify_all();
            for(auto& t : threads) {
                if(t.joinable()) {
                    t.join();
                }
            }
        }

        void waitIdle() {
            std::unique_lock<std::mutex> l(lock);
            idleCv.wait(l, [this] {
                return quit || (tasks.empty() && activeTasks == 0);
            });
        }

        // Caps every later image load at max_edge pixels on its longer side
        // (0: none), e.g. for low-memory handhelds. Loads may set a smaller cap.
        void set_max_texture_dimension(std::uint32_t max_edge) {
            std::scoped_lock<std::mutex> l(lock);
            maxTextureEdge = max_edge;
        }
        [[nodiscard]] std::uint32_t max_texture_dimension() const {
            std::scoped_lock<std::mutex> l(lock);
            return maxTextureEdge;
        }
        // Decoder used for capped loads; it can decode straight to the reduced
        // size (JPEG DCT scaling, streamed PNG rows) instead of decoding the
        // full image and shrinking it.
        void set_image_decoder(image_decoder decoder) {
            std::scoped_lock<std::mutex> l(lock);
            imageDecoder = decoder ? std::make_shared<const image_decoder>(std::move(decoder)) : nullptr;
        }
        // Loads an image no larger than max_edge on its longer side (the
        // loader-wide cap still applies when it is smaller).
        std::future<void> loadTexture(texture* texture, std::filesystem::path path, std::uint32_t max_edge) {
            return enqueue_image(texture, std::move(path), max_edge);
        }
        std::future<void> loadTexture(texture* texture, LoadDataView data, std::uint32_t max_edge) {
            return enqueue_image(texture, data, max_edge);
        }
        std::future<void> loadTexture(texture* texture, std::filesystem::path path) {
            return enqueue_image(texture, std::move(path), 0);
        }
        std::future<void> loadTexture(texture* texture, LoaderFunction loader) {
            std::future<void> f;
            {
                std::scoped_lock<std::mutex> l(lock);

                loading_state state = loading_state::none;
                if(!texture->state->compare_exchange_strong(state, loading_state::queued)) {
                    throw std::runtime_error("Texture is in invalid state");
                }

                tasks.push(LoadTask{.type = LoadType::Texture, .src = std::move(loader), .dst = texture, .promise = std::promise<void>(), .state = texture->state});
                f = tasks.back().promise.get_future();
            }
            cv.notify_one();
            return f;
        }
        std::future<void> loadTexture(texture* texture, LoadDataView data) {
            std::future<void> f;
            {
                std::scoped_lock<std::mutex> l(lock);

                loading_state state = loading_state::none;
                if(!texture->state->compare_exchange_strong(state, loading_state::queued)) {
                    throw std::runtime_error("Texture is in invalid state");
                }

                tasks.push(LoadTask{.type = LoadType::Texture, .src = data, .dst = texture, .promise = std::promise<void>(), .state = texture->state,
                    .max_edge = data.type == "RAW" ? 0u : maxTextureEdge, .decoder = imageDecoder});
                f = tasks.back().promise.get_future();
            }
            cv.notify_one();
            return f;
        }

        std::future<void> loadModel(abstract_model* model, std::filesystem::path filename) {
            std::future<void> f;
            {
                std::scoped_lock<std::mutex> l(lock);

                loading_state state = loading_state::none;
                if(!model->state->compare_exchange_strong(state, loading_state::queued)) {
                    throw std::runtime_error("Model is in invalid state");
                }

                tasks.push(LoadTask{.type = LoadType::Model, .src = filename, .dst = model, .promise = std::promise<void>(), .state = model->state});
                f = tasks.back().promise.get_future();
            }
            cv.notify_one();
            return f;
        }
        std::future<void> loadModel(abstract_model* model, LoadDataView data) {
            std::future<void> f;
            {
                std::scoped_lock<std::mutex> l(lock);

                loading_state state = loading_state::none;
                if(!model->state->compare_exchange_strong(state, loading_state::queued)) {
                    throw std::runtime_error("Model is in invalid state");
                }

                tasks.push(LoadTask{.type = LoadType::Model, .src = data, .dst = model, .promise = std::promise<void>(), .state = model->state});
                f = tasks.back().promise.get_future();
            }
            cv.notify_one();
            return f;
        }

        // Empty sampled texture for loadTexture(), or a sized one for direct
        // uploads. Colour images are sRGB; data images (normal maps, masks)
        // stay linear.
#if !defined(AUROREENGINE_BACKEND_GLES32)
        [[nodiscard]] texture make_texture(texture_encoding encoding = texture_encoding::srgb) const {
            return texture(device, allocator, vk::ImageUsageFlagBits::eSampled, format_of(encoding));
        }
        [[nodiscard]] texture make_texture(int width, int height, texture_encoding encoding = texture_encoding::srgb) const {
            return texture(device, allocator, width, height, vk::ImageUsageFlagBits::eSampled, format_of(encoding));
        }
        // A sized texture rhi::CommandList::read_back can copy from (captures,
        // tests); ordinary textures skip the extra usage.
        [[nodiscard]] texture make_readable_texture(int width, int height, texture_encoding encoding = texture_encoding::srgb) const {
            return texture(device, allocator, width, height,
                vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferSrc, format_of(encoding));
        }
        // Drains the device before textures that may still be sampled are freed.
        void wait_idle() const { device.waitIdle(); }

        vk::Device getDevice() const { return device; }
        vma::Allocator getAllocator() const { return allocator; }
    private:
        static vk::Format format_of(texture_encoding encoding) {
            return encoding == texture_encoding::linear ? vk::Format::eR8G8B8A8Unorm : vk::Format::eR8G8B8A8Srgb;
        }
        vk::Device device;
        vma::Allocator allocator;

        uint32_t transferFamily;
        uint32_t graphicsFamily;

        mutable std::mutex lock;
        std::recursive_mutex& queueLock;
#else
        [[nodiscard]] texture make_texture(texture_encoding encoding = texture_encoding::srgb) const {
            return texture(encoding);
        }
        [[nodiscard]] texture make_texture(int width, int height, texture_encoding encoding = texture_encoding::srgb) const {
            return texture(width, height, encoding);
        }
        [[nodiscard]] texture make_readable_texture(int width, int height, texture_encoding encoding = texture_encoding::srgb) const {
            return texture(width, height, encoding);
        }
        void wait_idle() { waitIdle(); }
    private:
        std::uint32_t maxTextureSize{4096};
        mutable std::mutex lock;
#endif
        std::uint32_t maxTextureEdge = 0;
        std::shared_ptr<const image_decoder> imageDecoder;

        // Caller holds no lock. The effective cap is the smaller non-zero of
        // the load's own and the loader-wide one.
        template<typename Source>
        std::future<void> enqueue_image(texture* texture, Source source, std::uint32_t max_edge) {
            std::future<void> f;
            {
                std::scoped_lock<std::mutex> l(lock);
                loading_state state = loading_state::none;
                if(!texture->state->compare_exchange_strong(state, loading_state::queued)) {
                    throw std::runtime_error("Texture is in invalid state");
                }
                const auto edge = !max_edge ? maxTextureEdge : !maxTextureEdge ? max_edge : std::min(max_edge, maxTextureEdge);
                tasks.push(LoadTask{.type = LoadType::Texture, .src = std::move(source), .dst = texture,
                    .promise = std::promise<void>(), .state = texture->state, .max_edge = edge, .decoder = imageDecoder});
                f = tasks.back().promise.get_future();
            }
            cv.notify_one();
            return f;
        }
        std::vector<std::thread> threads;
        std::queue<LoadTask> tasks;
        std::condition_variable cv;
        std::condition_variable idleCv;
        std::size_t activeTasks{};
        bool quit = false;

#if !defined(AUROREENGINE_BACKEND_GLES32)
        void loadThread(int index, vk::Queue queue) {
            vk::UniqueCommandPool pool;
            vk::UniqueCommandBuffer commandBuffer;
            vk::UniqueFence fence;
            vk::Buffer stagingBuffer;
            vma::Allocation allocation;
            {
                std::scoped_lock<std::mutex> l(lock);

                // Use transient + resettable command buffers to reduce pool-wide resets
                pool = device.createCommandPoolUnique(
                        vk::CommandPoolCreateInfo(vk::CommandPoolCreateFlagBits::eTransient | vk::CommandPoolCreateFlagBits::eResetCommandBuffer, transferFamily));
                commandBuffer = std::move(device.allocateCommandBuffersUnique(
                        vk::CommandBufferAllocateInfo(pool.get(), vk::CommandBufferLevel::ePrimary, 1)).back());
                fence = device.createFenceUnique(vk::FenceCreateInfo());

                vk::BufferCreateInfo buffer_info({}, stagingSize, vk::BufferUsageFlagBits::eTransferSrc, vk::SharingMode::eExclusive);
                vma::AllocationCreateInfo alloc_info({}, vma::MemoryUsage::eCpuToGpu);
                std::tie(stagingBuffer, allocation) = allocator.createBuffer(buffer_info, alloc_info);
            }

            spdlog::info("[Resource Loader {}]: Started", index);
            std::unique_lock<std::mutex> l(lock);
            do
            {
                cv.wait(l, [this]{
                    return (tasks.size() || quit);
                });

                if(!quit && tasks.size())
                {
                    auto task = std::move(tasks.front());
                    tasks.pop();
                    ++activeTasks;
                    l.unlock();

                    if(task.state->load() != loading_state::queued) {
                        spdlog::debug("[Resource Loader {}] Task {} is already destroyed", index, task.source_name());
                        task.promise.set_value();
                        l.lock();
                        --activeTasks;
                        if(tasks.empty() && activeTasks == 0) {
                            idleCv.notify_all();
                        }
                        continue;
                    }

                    spdlog::debug("[Resource Loader {}] Loading {}", index,task.source_name());
                    auto t0 = std::chrono::high_resolution_clock::now();
                    std::exception_ptr error;
                    bool okay = false;
                    bool submitted = false;
                    // A large texture may own dedicated staging. Keep it
                    // alive through submission and the completed GPU fence.
                    std::shared_ptr<void> stagingOwner;
                    try {
                        if(task.type == LoadType::Texture)
                        {
                            okay = load_texture(index, task, lock, device, allocator, allocation, commandBuffer.get(), nullptr, stagingSize, stagingBuffer, stagingOwner);
                        }
                        else if(task.type == LoadType::Model)
                        {
                            okay = load_model(index, task, device, allocator, allocation, commandBuffer.get(), stagingSize, stagingBuffer);
                        }
                        if(okay) {
                            std::array<vk::SubmitInfo, 1> submits = {
                                vk::SubmitInfo({}, {}, commandBuffer.get(), {})
                            };
                            {
                                // VkQueue is externally synchronized. The render
                                // loop and all loader workers sharing this queue
                                // serialize submission through the queue lock.
                                std::scoped_lock queueGuard(queueLock);
                                submitted = true;
                                queue.submit(submits, fence.get());
                            }
                            vk::Result result = device.waitForFences(fence.get(), true, UINT64_MAX);
                            if(result != vk::Result::eSuccess)
                            {
                                throw std::runtime_error("Resource upload fence failed: "+vk::to_string(result));
                            }
                            submitted = false;
                            // Reset only the command buffer and fence instead of the entire pool
                            commandBuffer.get().reset();
                            device.resetFences(fence.get());

                            if(std::holds_alternative<texture*>(task.dst))
                                std::get<texture*>(task.dst)->loaded.store(true, std::memory_order_release);
                            else if(std::holds_alternative<abstract_model*>(task.dst))
                                std::get<abstract_model*>(task.dst)->loaded = true;

                            auto t1 = std::chrono::high_resolution_clock::now();
                            auto time = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
                            spdlog::debug("[Resource Loader {}] Loaded {} into {} in {} ms", index,
                                task.source_name(),
                                std::holds_alternative<texture*>(task.dst) ? static_cast<void*>(std::get<texture*>(task.dst)->image) :
                                (std::holds_alternative<abstract_model*>(task.dst) ? std::get<0>(std::get<abstract_model*>(task.dst)->get_vertex_buffer()) : nullptr),
                                time
                            );
                        }
                    } catch(const std::exception& e) {
                        error = std::current_exception();
                        spdlog::error("[Resource Loader {}] Failed loading {}: {}", index, task.source_name(), e.what());
                    } catch(...) {
                        error = std::current_exception();
                        spdlog::error("[Resource Loader {}] Failed loading {} with unknown exception", index, task.source_name());
                    }

                    if(error) {
                        if(submitted) {
                            // Never release dedicated staging or reset an
                            // in-flight command buffer after a failed wait.
                            // Device loss can also make draining fail; there
                            // is then no successful GPU completion to await.
                            try {std::scoped_lock queueGuard(queueLock);queue.waitIdle();}catch(...){}
                        }
                        try {
                            commandBuffer.get().reset();
                            device.resetFences(fence.get());
                        } catch(...) {
                        }
                    }
                    if(!okay && !error) {
                        error = std::make_exception_ptr(std::runtime_error("Failed loading " + task.source_name()));
                    }

                    task.state->store(loading_state::loaded, std::memory_order_release);
                    task.state->notify_all();

                    if(error) {
                        task.promise.set_exception(error);
                    } else {
                        task.promise.set_value();
                    }

                    l.lock();
                    --activeTasks;
                    if(tasks.empty() && activeTasks == 0) {
                        idleCv.notify_all();
                    }
                }
            } while(!quit);

            allocator.destroyBuffer(stagingBuffer, allocation);
            spdlog::info("[Resource Loader {}]: Quit", index);
        }

        constexpr static vk::DeviceSize stagingSize = 1*1024*1024;
#else
        void loadThreadGles(int index) {
            spdlog::info("[Resource Loader {}]: Started (GLES32)", index);
            std::unique_lock<std::mutex> l(lock);
            do {
                cv.wait(l, [this]{ return !tasks.empty() || quit; });
                if(!quit && !tasks.empty()) {
                    auto task = std::move(tasks.front());
                    tasks.pop();
                    ++activeTasks;
                    l.unlock();

                    if(task.state->load() != loading_state::queued) {
                        task.promise.set_value();
                        l.lock();
                        --activeTasks;
                        if(tasks.empty() && activeTasks == 0) idleCv.notify_all();
                        continue;
                    }

                    std::exception_ptr error;
                    bool okay = false;
                    try {
                        if(task.type == LoadType::Texture) {
                            okay = load_texture_gles(index, task, lock, maxTextureSize);
                            if(okay && std::holds_alternative<texture*>(task.dst))
                                std::get<texture*>(task.dst)->loaded.store(true, std::memory_order_release);
                        }
                    } catch(...) {
                        error = std::current_exception();
                    }
                    if(!okay && !error)
                        error = std::make_exception_ptr(std::runtime_error("Failed loading " + task.source_name()));

                    task.state->store(loading_state::loaded, std::memory_order_release);
                    task.state->notify_all();
                    if(error) task.promise.set_exception(error);
                    else task.promise.set_value();

                    l.lock();
                    --activeTasks;
                    if(tasks.empty() && activeTasks == 0) idleCv.notify_all();
                }
            } while(!quit);
            spdlog::info("[Resource Loader {}]: Quit", index);
        }
#endif
};

}
