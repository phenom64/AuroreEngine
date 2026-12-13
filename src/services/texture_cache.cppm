/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <span>
#include <system_error>
#include <vector>

export module auroreengine:texture_cache;

import :resource_loader;
import :texture;
import :window;

namespace auroreengine {

export struct texture_cache_config {
  // Resident texture memory (RGBA8, before mips) the cache trims back to.
  std::uint64_t max_bytes{64ULL * 1024 * 1024};
  // Entry count that triggers a trim, and the count a trim leaves.
  std::size_t max_entries{48};
  std::size_t retain_entries{36};
  // Loads running at once; further requests wait for a later frame.
  std::size_t max_in_flight{4};
  // Longer-edge cap for every texture (0: the loader's own cap only).
  std::uint32_t max_dimension{0};
};

export enum class texture_cache_state : std::uint8_t { absent, loading, ready, failed };

// Path-keyed image textures for views that show many files at once (icons,
// covers, thumbnails). Each path loads once and stays resident while it is
// requested; entries no longer requested are evicted, least recently used
// first, when the cache is over budget. Evicted textures are released after
// the frames that may still sample them (window::retire_after_flight).
//
// Render-thread use per frame: begin_frame(), request() what is visible,
// find() to draw, trim().
export class texture_cache {
public:
  explicit texture_cache(resource_loader &loader, window *win = nullptr, texture_cache_config config = {})
      : loader_(&loader), window_(win), config_(config) {
    config_.retain_entries = std::min(config_.retain_entries, config_.max_entries);
  }
  texture_cache(const texture_cache &) = delete;
  texture_cache &operator=(const texture_cache &) = delete;
  ~texture_cache() {
    // A queued load writes into its texture until its future completes.
    wait();
    if (!window_) return;
    for (auto &[path, item] : items_)
      if (item.image) window_->retire_after_flight(std::shared_ptr<void>(std::move(item.image)));
  }

  // Publishes finished loads and starts a new frame of requests.
  void begin_frame() {
    for (auto &[path, item] : items_) {
      if (!item.ready.valid() || item.ready.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
      try {
        item.ready.get();
      } catch (...) {
        item.failed = true;
      }
      if (item.failed || !item.image || !item.image->loaded || item.image->width <= 0 || item.image->height <= 0) {
        item.failed = true;
        item.image.reset();
        item.bytes = 0;
      } else {
        item.bytes = static_cast<std::uint64_t>(item.image->width) * static_cast<std::uint64_t>(item.image->height) * 4;
      }
    }
    ++frame_;
  }

  // Keeps path resident this frame and starts its load when a slot is free.
  texture_cache_state request(const std::filesystem::path &path) {
    if (path.empty()) return texture_cache_state::absent;
    if (const auto found = items_.find(path); found != items_.end()) {
      found->second.used = frame_;
      return state_of(found->second);
    }
    if (in_flight() >= config_.max_in_flight) return texture_cache_state::absent;
    entry item;
    item.used = frame_;
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error) || error) {
      item.failed = true;
    } else {
      try {
        item.image = std::make_shared<texture>(loader_->make_texture());
        item.ready = loader_->loadTexture(item.image.get(), path, config_.max_dimension);
      } catch (...) {
        item.image.reset();
        item.failed = true;
      }
    }
    const auto state = state_of(item);
    items_.emplace(path, std::move(item));
    return state;
  }

  // The loaded texture for path, or nullptr while it is absent, loading or
  // failed. Does not request it.
  [[nodiscard]] const texture *find(const std::filesystem::path &path) const {
    if (path.empty()) return nullptr;
    const auto found = items_.find(path);
    if (found == items_.end() || state_of(found->second) != texture_cache_state::ready) return nullptr;
    return found->second.image.get();
  }
  [[nodiscard]] texture_cache_state state(const std::filesystem::path &path) const {
    const auto found = items_.find(path);
    return found == items_.end() ? texture_cache_state::absent : state_of(found->second);
  }

  // Evicts entries not requested this frame, least recently used first,
  // while the cache exceeds its byte budget or entry cap (then down to
  // retain_entries). Loads in progress and pinned paths stay.
  void trim(std::span<const std::filesystem::path> pinned = {}) {
    const bool over_count = items_.size() > config_.max_entries;
    if (!over_count && bytes() <= config_.max_bytes) return;
    std::vector<map_type::iterator> stale;
    for (auto it = items_.begin(); it != items_.end(); ++it)
      if (!it->second.ready.valid() && it->second.used < frame_ && !std::ranges::contains(pinned, it->first))
        stale.push_back(it);
    std::ranges::sort(stale, {}, [](const auto &it) { return it->second.used; });
    auto total = bytes();
    for (const auto &it : stale) {
      const bool count_ok = !over_count || items_.size() <= config_.retain_entries;
      if (count_ok && total <= config_.max_bytes) break;
      total -= it->second.bytes;
      release(it->second);
      items_.erase(it);
    }
  }

  // Forgets failed lookups so they are tried again (files may have appeared).
  void forget_failed() {
    std::erase_if(items_, [](const auto &item) { return item.second.failed; });
  }
  // Releases every texture; loads in progress finish first.
  void clear() {
    wait();
    for (auto &[path, item] : items_) release(item);
    items_.clear();
  }
  void wait() {
    for (auto &[path, item] : items_)
      if (item.ready.valid()) item.ready.wait();
  }

  [[nodiscard]] std::uint64_t bytes() const {
    std::uint64_t total = 0;
    for (const auto &[path, item] : items_) total += item.bytes;
    return total;
  }
  [[nodiscard]] std::size_t size() const { return items_.size(); }
  [[nodiscard]] const texture_cache_config &config() const { return config_; }

private:
  struct entry {
    std::shared_ptr<texture> image;
    std::future<void> ready;
    std::uint64_t used{};
    std::uint64_t bytes{};
    bool failed{};
  };
  using map_type = std::map<std::filesystem::path, entry>;

  static texture_cache_state state_of(const entry &item) {
    if (item.failed) return texture_cache_state::failed;
    if (item.ready.valid()) return texture_cache_state::loading;
    return item.image ? texture_cache_state::ready : texture_cache_state::failed;
  }
  std::size_t in_flight() const {
    return static_cast<std::size_t>(std::ranges::count_if(items_, [](const auto &item) { return item.second.ready.valid(); }));
  }
  // Only entries whose load has completed reach here.
  void release(entry &item) {
    if (!item.image) return;
    if (window_) window_->retire_after_flight(std::shared_ptr<void>(std::move(item.image)));
    else loader_->wait_idle();
    item.image.reset();
  }

  resource_loader *loader_;
  window *window_;
  texture_cache_config config_;
  map_type items_;
  std::uint64_t frame_{1};
};

} // namespace auroreengine
