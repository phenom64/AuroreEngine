// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <aurore/input/button_repeat.hpp>

#include <cassert>
#include <optional>

namespace {

void held_direction_repeats_after_delay() {
  aurore::input::ButtonRepeat<4> input;
  assert(input.press(0, true, 1.0));
  assert(!input.press(0, true, 1.1)); // still held
  assert(!input.repeat(1.29, 0.1));
  assert(input.repeat(1.30, 0.1) == std::optional<unsigned>{0});
  assert(!input.repeat(1.35, 0.1));
  assert(input.repeat(1.41, 0.1) == std::optional<unsigned>{0});
  input.release(0);
  assert(!input.repeat(2.0, 0.1));
}

void latest_direction_takes_over_repeat() {
  aurore::input::ButtonRepeat<4> input;
  assert(input.press(0, true, 0.0));
  assert(input.press(1, true, 0.1));
  input.release(0); // the older direction no longer stops the repeat
  assert(input.repeat(0.4, 0.1) == std::optional<unsigned>{1});
}

void bounce_is_rejected_for_buttons() {
  aurore::input::ButtonRepeat<4> input;
  assert(input.press(2, false, 0.0));
  input.release(2);
  assert(!input.press(2, false, 0.2)); // inside the 0.28 s gap
  input.release(2);
  assert(input.press(2, false, 0.5));
  assert(!input.press(9, false, 0.0)); // out of range
}

void custom_timing_and_trigger_hysteresis() {
  aurore::input::ButtonRepeat<2, 1> input{{.initial_delay = 0.5, .bounce_gap = 0.0, .trigger_press = 100, .trigger_release = 50}};
  assert(input.press(1, true, 0.0));
  assert(!input.repeat(0.4, 0.1));
  assert(input.repeat(0.5, 0.1));
  assert(input.trigger(0, 99) == std::nullopt);
  assert(input.trigger(0, 100) == std::optional<bool>{true});
  assert(input.trigger(0, 60) == std::nullopt);
  assert(input.trigger(0, 50) == std::optional<bool>{false});
  assert(input.trigger(1, 200) == std::nullopt);
  input.clear();
  assert(!input.repeat(10.0, 0.1));
}

} // namespace

int main() {
  held_direction_repeats_after_delay();
  latest_direction_takes_over_repeat();
  bounce_is_rejected_for_buttons();
  custom_timing_and_trigger_hysteresis();
  return 0;
}
