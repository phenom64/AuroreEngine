/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <utility>

#include <aurore/audio/one_shot.hpp>

export module auroreengine:one_shot_player;

import sdl2;

namespace auroreengine {

// aurore::audio::OneShotPlayer on SDL_mixer: short cues (UI navigation,
// notifications) decoded up front and mixed on any free channel. The product
// maps its actions to cue ids and loads each cue from its own files.
export class mixer_one_shot_player final : public aurore::audio::OneShotPlayer {
public:
  using cue_id = aurore::audio::SemanticCueId;

  // Loads the first candidate that decodes as cue. With none playable it
  // returns false and keeps the cue's previous sound (clear_cue() drops it).
  // Needs the mixer to be open.
  bool load_cue(cue_id cue, std::span<const std::filesystem::path> candidates) {
    for (const auto &path : candidates) {
      if (path.empty()) continue;
      const auto text = path.u8string();
      const std::string utf8(text.begin(), text.end());
      if (auto *chunk = sdl::mix::LoadWAV(utf8.c_str())) {
        cues_[cue.value] = sdl::mix::unique_chunk{chunk};
        return true;
      }
    }
    return false;
  }
  bool load_cue(cue_id cue, std::initializer_list<std::filesystem::path> candidates) {
    return load_cue(cue, std::span<const std::filesystem::path>{candidates.begin(), candidates.size()});
  }
  void clear_cue(cue_id cue) { cues_.erase(cue.value); }
  // Frees every cue; call before the mixer closes.
  void clear() { cues_.clear(); }
  [[nodiscard]] bool has_cue(cue_id cue) const { return cues_.contains(cue.value); }

  // Mixer volume (0-128) each cue plays at before its request's gain.
  void set_volume(int volume) { volume_ = std::clamp(volume, 0, 128); }
  [[nodiscard]] int volume() const { return volume_; }

  [[nodiscard]] aurore::Result<aurore::audio::OneShotOutcome>
  play_one_shot(const aurore::audio::OneShotRequest &request) override {
    using aurore::audio::OneShotAvailability;
    const auto found = cues_.find(request.cue.value);
    if (!request.cue || found == cues_.end() || !found->second)
      return aurore::audio::OneShotOutcome{OneShotAvailability::unavailable, "cue not loaded"};
    if (sdl::mix::QuerySpec(nullptr, nullptr, nullptr) == 0)
      return aurore::audio::OneShotOutcome{OneShotAvailability::unavailable, "audio device closed"};
    auto *chunk = found->second.get();
    sdl::mix::VolumeChunk(chunk, static_cast<int>(std::lround(volume_ * std::clamp(request.gain, 0.0F, 1.0F))));
    const auto fade_in = static_cast<int>(request.fade_in.count());
    const int channel = fade_in > 0 ? sdl::mix::FadeInChannel(-1, chunk, 0, fade_in) : sdl::mix::PlayChannel(-1, chunk, 0);
    if (channel < 0) {
      // SDL_mixer reports a busy mixer and a real failure alike as -1.
      const std::string error = sdl::mix::GetError();
      if (error.find("No free channels") != std::string::npos)
        return aurore::audio::OneShotOutcome{OneShotAvailability::unavailable, "no free mixer channel"};
      return std::unexpected(aurore::Error{.domain = aurore::ErrorDomain::audio, .code = 1, .message = error,
                                           .suggested_recovery = aurore::SuggestedRecovery::ignore});
    }
    if (request.fade_out.count() > 0)
      return aurore::audio::OneShotOutcome{OneShotAvailability::degraded, "fade-out is not applied to one-shots"};
    return aurore::audio::OneShotOutcome{OneShotAvailability::played, {}};
  }

private:
  std::map<std::uint64_t, sdl::mix::unique_chunk> cues_;
  int volume_{128};
};

} // namespace auroreengine
