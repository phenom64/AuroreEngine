// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <array>
#include <cstddef>
#include <optional>

namespace aurore::input {

struct ButtonRepeatTiming final {
  // Held repeatable buttons first repeat this long after the press.
  double initial_delay{0.300};
  // A non-repeatable button pressed again sooner than this is a bounce.
  double bounce_gap{0.280};
  // Analog trigger hysteresis (SDL axis units): pressed at or above press,
  // released at or below release, so jitter around a hold is ignored.
  int trigger_press{16384};
  int trigger_release{8192};
};

// Debounced button presses, auto-repeat for one held direction at a time,
// and analog triggers read as buttons. Times are seconds on any monotonic
// clock; the caller supplies the repeat interval each frame so it can follow
// the UI's scroll speed.
template <std::size_t Buttons, std::size_t Triggers = 2> class ButtonRepeat {
public:
  explicit ButtonRepeat(ButtonRepeatTiming timing = {}) : timing_(timing) {}

  // True when the press counts. A repeatable press also starts repeating.
  bool press(unsigned button, bool repeatable, double seconds) {
    if (button >= held_.size() || held_[button]) return false;
    held_[button] = true;
    if (!repeatable && seen_[button] && seconds - last_[button] < timing_.bounce_gap) return false;
    seen_[button] = true;
    last_[button] = seconds;
    if (repeatable) {
      repeating_ = button;
      next_ = seconds + timing_.initial_delay;
    }
    return true;
  }
  void release(unsigned button) {
    if (button < held_.size()) held_[button] = false;
    if (repeating_ && *repeating_ == button) repeating_.reset();
  }
  // The held button when it is due to repeat again.
  std::optional<unsigned> repeat(double seconds, double interval) {
    if (!repeating_ || seconds < next_) return {};
    next_ = seconds + interval;
    return repeating_;
  }
  // true on press, false on release, nothing while the state holds.
  std::optional<bool> trigger(unsigned index, int value) {
    if (index >= triggers_.size()) return {};
    auto &held = triggers_[index];
    if (!held && value >= timing_.trigger_press) {
      held = true;
      return true;
    }
    if (held && value <= timing_.trigger_release) {
      held = false;
      return false;
    }
    return {};
  }
  void clear() {
    held_.fill(false);
    triggers_.fill(false);
    repeating_.reset();
  }

private:
  ButtonRepeatTiming timing_;
  std::array<bool, Buttons> held_{}, seen_{};
  std::array<double, Buttons> last_{};
  std::array<bool, Triggers> triggers_{};
  std::optional<unsigned> repeating_;
  double next_{};
};

} // namespace aurore::input
