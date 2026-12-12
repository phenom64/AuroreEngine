/* SPDX-License-Identifier: MPL-2.0 */
#include "../../src/pipeline_cache_policy.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::vector<std::uint8_t> make_cache_blob(
    std::uint32_t header_size,
    VkPipelineCacheHeaderVersion version,
    std::uint32_t vendor_id,
    std::uint32_t device_id,
    const std::array<std::uint8_t, VK_UUID_SIZE>& uuid,
    const std::vector<std::uint8_t>& payload)
{
    VkPipelineCacheHeaderVersionOne header{};
    header.headerSize = header_size;
    header.headerVersion = version;
    header.vendorID = vendor_id;
    header.deviceID = device_id;
    std::memcpy(header.pipelineCacheUUID, uuid.data(), VK_UUID_SIZE);

    std::vector<std::uint8_t> blob(sizeof(header) + payload.size());
    std::memcpy(blob.data(), &header, sizeof(header));
    if(!payload.empty()) {
        std::memcpy(blob.data() + sizeof(header), payload.data(), payload.size());
    }
    return blob;
}

} // namespace

int main()
{
    using namespace auroreengine::detail;

    const std::uint32_t vendor_id = 0x1002u;
    const std::uint32_t device_id = 0x7340u;
    const std::array<std::uint8_t, VK_UUID_SIZE> uuid = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
        0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
    };
    const std::vector<std::uint8_t> binary_payload = {0x00, 0x0A, 0x0D, 0x1A, 0x7F, 0x80, 0xFE, 0xFF};

    const auto valid_blob = make_cache_blob(
        sizeof(VkPipelineCacheHeaderVersionOne),
        VK_PIPELINE_CACHE_HEADER_VERSION_ONE,
        vendor_id,
        device_id,
        uuid,
        binary_payload);

    // 1. Header validation checks.
    if(!pipeline_cache_header_matches(valid_blob, vendor_id, device_id, uuid)) return 1;
    if(pipeline_cache_header_matches({}, vendor_id, device_id, uuid)) return 2;

    auto truncated = valid_blob;
    truncated.resize(sizeof(VkPipelineCacheHeaderVersionOne) - 1);
    if(pipeline_cache_header_matches(truncated, vendor_id, device_id, uuid)) return 3;

    const auto bad_vendor = make_cache_blob(
        sizeof(VkPipelineCacheHeaderVersionOne), VK_PIPELINE_CACHE_HEADER_VERSION_ONE,
        vendor_id + 1, device_id, uuid, binary_payload);
    if(pipeline_cache_header_matches(bad_vendor, vendor_id, device_id, uuid)) return 4;

    const auto bad_device = make_cache_blob(
        sizeof(VkPipelineCacheHeaderVersionOne), VK_PIPELINE_CACHE_HEADER_VERSION_ONE,
        vendor_id, device_id + 1, uuid, binary_payload);
    if(pipeline_cache_header_matches(bad_device, vendor_id, device_id, uuid)) return 5;

    auto other_uuid = uuid;
    other_uuid[15] ^= 0xFF;
    const auto bad_uuid = make_cache_blob(
        sizeof(VkPipelineCacheHeaderVersionOne), VK_PIPELINE_CACHE_HEADER_VERSION_ONE,
        vendor_id, device_id, other_uuid, binary_payload);
    if(pipeline_cache_header_matches(bad_uuid, vendor_id, device_id, uuid)) return 6;

    const auto bad_header_size = make_cache_blob(
        16u, VK_PIPELINE_CACHE_HEADER_VERSION_ONE,
        vendor_id, device_id, uuid, binary_payload);
    if(pipeline_cache_header_matches(bad_header_size, vendor_id, device_id, uuid)) return 7;

    // Set up a unique temp directory for file I/O tests.
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto temp_dir = std::filesystem::temp_directory_path() / ("aurore_pipeline_cache_test_" + std::to_string(stamp));
    const auto cache_path = temp_dir / "OpenXMB" / "pipeline_cache.bin";
    struct Cleanup {
        std::filesystem::path dir;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove_all(dir, ec);
        }
    } cleanup{temp_dir};

    // 2. Empty writes are ignored; atomic binary write preserves all byte values cleanly.
    if(write_pipeline_cache_file(cache_path, {})) return 8;
    if(std::filesystem::exists(cache_path)) return 9;

    if(!write_pipeline_cache_file(cache_path, valid_blob)) return 10;
    auto temp_sibling = cache_path;
    temp_sibling += ".tmp";
    if(std::filesystem::exists(temp_sibling)) return 11;
    if(read_pipeline_cache_file(cache_path) != valid_blob) return 12;

    // 3. Valid cache is passed straight to driver create_fn without fallback.
    {
        int calls = 0;
        std::size_t loaded_size = 0;
        const int handle = create_pipeline_cache_with_fallback(
            cache_path, vendor_id, device_id, uuid,
            [&](std::size_t size, const void* ptr) {
                ++calls;
                loaded_size = size;
                if(size != valid_blob.size() || ptr == nullptr) {
                    throw std::runtime_error("unexpected initial data");
                }
                return 42;
            });
        if(handle != 42 || calls != 1 || loaded_size != valid_blob.size()) return 13;
        if(!std::filesystem::exists(cache_path)) return 14;
    }

    // 4. Driver failure (e.g. MoltenVK ErrorInitializationFailed) purges bad file and falls back to empty cache.
    {
        int calls = 0;
        std::string warning;
        const int handle = create_pipeline_cache_with_fallback(
            cache_path, vendor_id, device_id, uuid,
            [&](std::size_t size, const void* ptr) {
                ++calls;
                if(size > 0 && ptr != nullptr) {
                    throw std::runtime_error("vk::Device::createPipelineCacheUnique: ErrorInitializationFailed");
                }
                if(size != 0 || ptr != nullptr) {
                    throw std::runtime_error("expected empty fallback");
                }
                return 99;
            },
            [&](std::string_view msg) { warning = std::string(msg); });
        if(handle != 99 || calls != 2) return 15;
        if(warning.find("ErrorInitializationFailed") == std::string::npos) return 16;
        if(std::filesystem::exists(cache_path)) return 17;
    }

    // 5. Incompatible header is discarded without even calling driver with stale data.
    if(!write_pipeline_cache_file(cache_path, bad_uuid)) return 18;
    {
        int calls = 0;
        std::string warning;
        const int handle = create_pipeline_cache_with_fallback(
            cache_path, vendor_id, device_id, uuid,
            [&](std::size_t size, const void* ptr) {
                ++calls;
                if(size != 0 || ptr != nullptr) {
                    throw std::runtime_error("stale cache should not be passed to driver");
                }
                return 7;
            },
            [&](std::string_view msg) { warning = std::string(msg); });
        if(handle != 7 || calls != 1) return 19;
        if(warning.empty()) return 20;
        if(std::filesystem::exists(cache_path)) return 21;
    }

    std::cout << "Pipeline cache policy tests passed\n";
    return 0;
}
