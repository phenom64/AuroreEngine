/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace auroreengine::detail {

inline bool pipeline_cache_header_matches(
    std::span<const std::uint8_t> data,
    std::uint32_t vendor_id,
    std::uint32_t device_id,
    std::span<const std::uint8_t, VK_UUID_SIZE> uuid) noexcept
{
    if(data.size() < sizeof(VkPipelineCacheHeaderVersionOne)) {
        return false;
    }

    VkPipelineCacheHeaderVersionOne header{};
    std::memcpy(&header, data.data(), sizeof(header));

    if(header.headerSize < sizeof(VkPipelineCacheHeaderVersionOne) || header.headerSize > data.size()) {
        return false;
    }
    if(header.headerVersion != VK_PIPELINE_CACHE_HEADER_VERSION_ONE) {
        return false;
    }
    if(header.vendorID != vendor_id || header.deviceID != device_id) {
        return false;
    }
    return std::memcmp(header.pipelineCacheUUID, uuid.data(), VK_UUID_SIZE) == 0;
}

inline std::vector<std::uint8_t> read_pipeline_cache_file(const std::filesystem::path& path)
{
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if(ec || size == 0) {
        return {};
    }

    std::ifstream in(path, std::ios::binary);
    if(!in) {
        return {};
    }

    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if(!in || static_cast<std::size_t>(in.gcount()) != data.size()) {
        return {};
    }
    return data;
}

inline bool write_pipeline_cache_file(const std::filesystem::path& path, std::span<const std::uint8_t> data)
{
    if(data.empty()) {
        return false;
    }

    std::error_code ec;
    if(const auto parent = path.parent_path(); !parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if(ec) {
            return false;
        }
    }

    auto temp_path = path;
    temp_path += ".tmp";

    {
        std::ofstream out(temp_path, std::ios::binary | std::ios::trunc);
        if(!out) {
            return false;
        }
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        out.flush();
        if(!out.good()) {
            out.close();
            std::filesystem::remove(temp_path, ec);
            return false;
        }
    }

    std::filesystem::rename(temp_path, path, ec);
    if(ec) {
        std::filesystem::remove(temp_path, ec);
        return false;
    }
    return true;
}

template <class CreateFn>
auto create_pipeline_cache_with_fallback(
    const std::filesystem::path& path,
    std::uint32_t vendor_id,
    std::uint32_t device_id,
    std::span<const std::uint8_t, VK_UUID_SIZE> uuid,
    CreateFn&& create_fn,
    const std::function<void(std::string_view)>& on_warn = {})
{
    std::error_code exists_ec;
    if(std::filesystem::exists(path, exists_ec) && !exists_ec) {
        const auto data = read_pipeline_cache_file(path);
        if(pipeline_cache_header_matches(data, vendor_id, device_id, uuid)) {
            try {
                return create_fn(data.size(), data.data());
            } catch(const std::exception& e) {
                if(on_warn) {
                    on_warn(std::string("Failed to load pipeline cache '") + path.string() +
                            "' (" + e.what() + "); discarding cache and rebuilding");
                }
            } catch(...) {
                if(on_warn) {
                    on_warn(std::string("Failed to load pipeline cache '") + path.string() +
                            "'; discarding cache and rebuilding");
                }
            }
        } else if(on_warn) {
            on_warn(std::string("Discarding incompatible or corrupt pipeline cache '") + path.string() + "'");
        }

        std::error_code remove_ec;
        std::filesystem::remove(path, remove_ec);
    }

    return create_fn(0, nullptr);
}

} // namespace auroreengine::detail
