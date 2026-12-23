#include <cstdint>
#include <future>
#include <vector>

import auroreengine;
import spdlog;

#include "example_phase.hpp"

// Clears the window every frame: the smallest phase.
class simple_phase : public example_phase {
public:
  using example_phase::example_phase;
};

int main() {
  return run_example("Simple Example", "simple-example", [](auroreengine::window *win) { return new simple_phase(win); });
}
