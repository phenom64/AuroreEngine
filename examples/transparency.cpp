#include <cstdint>
#include <future>
#include <memory>
#include <string>
#include <vector>

#include <X11/Xlib.h>
#include <X11/Xutil.h>

import auroreengine;
import sdl2;
import spdlog;

#include "example_phase.hpp"

// Clears a 32-bit X11 window to a half-transparent orange.
class transparent_phase : public example_phase {
public:
  explicit transparent_phase(auroreengine::window *win) : example_phase(win) {
    clear = auroreengine::rhi::ClearValue::rgba(0.5f, 0.25f, 0.0f, 0.5f);
  }
};

int main() {
  spdlog::set_level(spdlog::level::debug);
  auroreengine::window_config config;
  config.title = "Transparency Example";
  config.name = "transparency-example";
  {
    std::unique_ptr<Display, decltype(&XCloseDisplay)> display(XOpenDisplay(nullptr), XCloseDisplay);
    if (!display) {
      spdlog::error("Failed to open X display");
      return 1;
    }
    XVisualInfo visualInfo;
    if (!XMatchVisualInfo(display.get(), DefaultScreen(display.get()), 32, TrueColor, &visualInfo)) {
      spdlog::error("Failed to find visual info");
      return 1;
    }
    config.sdl_hints[sdl::hints::video_x11_window_visualid] = std::to_string(visualInfo.visualid);
  }
  auroreengine::window window{config};
  window.init();
  window.set_phase(new transparent_phase(&window));
  window.loop();
}
