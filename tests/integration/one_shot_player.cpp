// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// mixer_one_shot_player against SDL's dummy audio driver: cue loading and
// replacement, gain, fades, missing cues and a closed device.
#include <aurore/audio/one_shot.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

import auroreengine;
import sdl2;

namespace {
using aurore::audio::OneShotAvailability;

void require(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}

// 0.1 s of 16-bit mono PCM.
void write_wav(const std::filesystem::path &path) {
  constexpr std::uint32_t rate = 22050, samples = rate / 10, bytes = samples * 2;
  std::ofstream out(path, std::ios::binary);
  const auto u32 = [&](std::uint32_t v) { out.write(reinterpret_cast<const char *>(&v), 4); };
  const auto u16 = [&](std::uint16_t v) { out.write(reinterpret_cast<const char *>(&v), 2); };
  out.write("RIFF", 4); u32(36 + bytes); out.write("WAVEfmt ", 8);
  u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
  out.write("data", 4); u32(bytes);
  for (std::uint32_t i = 0; i < samples; ++i) u16(static_cast<std::uint16_t>((i % 50) * 400));
}
} // namespace

int main() try {
  const auto directory = std::filesystem::temp_directory_path() / "aurore_one_shot_player_test";
  std::filesystem::create_directories(directory);
  const auto wav = directory / "cue.wav";
  write_wav(wav);

  sdl::SetHint("SDL_AUDIODRIVER", "dummy");
  require(sdl::InitSubSystem(0x00000010u /* SDL_INIT_AUDIO */) == 0, "SDL audio did not start");
  require(sdl::mix::OpenAudio(22050, sdl::mix::default_format, 1, 512) == 0, "Mixer did not open");

  const aurore::audio::SemanticCueId ok{1}, missing{2};
  {
    auroreengine::mixer_one_shot_player player;
    require(!player.load_cue(ok, {directory / "absent.wav", std::filesystem::path{}}), "Absent files must not load");
    require(!player.has_cue(ok), "Failed load must not create a cue");
    require(player.load_cue(ok, {directory / "absent.wav", wav}), "Later candidate must load");
    require(!player.load_cue(ok, {directory / "absent.wav"}) && player.has_cue(ok), "Failed reload keeps the cue");

    player.set_volume(200);
    require(player.volume() == 128, "Volume clamps to the mixer range");
    auto played = player.play_one_shot({.cue = ok, .gain = 0.5F});
    require(played && played->availability == OneShotAvailability::played, "Loaded cue must play");
    played = player.play_one_shot({.cue = ok, .fade_in = std::chrono::milliseconds{20}});
    require(played && played->availability == OneShotAvailability::played, "Fade-in must play");
    played = player.play_one_shot({.cue = ok, .fade_out = std::chrono::milliseconds{20}});
    require(played && played->availability == OneShotAvailability::degraded, "Fade-out is reported as degraded");
    played = player.play_one_shot({.cue = missing});
    require(played && played->availability == OneShotAvailability::unavailable, "Missing cue is unavailable");
    played = player.play_one_shot({});
    require(played && played->availability == OneShotAvailability::unavailable, "Empty cue is unavailable");
    player.clear_cue(ok);
    require(!player.has_cue(ok), "clear_cue drops the cue");
    require(player.load_cue(ok, {wav}), "Cue reloads");

    sdl::mix::HaltChannel(-1);
    sdl::mix::CloseAudio();
    played = player.play_one_shot({.cue = ok});
    require(played && played->availability == OneShotAvailability::unavailable, "Closed device is unavailable");
    player.clear();
  }
  std::filesystem::remove_all(directory);
  std::cout << "One-shot player cue, gain, fade and device-state checks passed\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << error.what() << '\n';
  return 1;
}
