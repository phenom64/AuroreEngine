#include <array>
#include <cstdint>
#include <future>
#include <vector>

import auroreengine;
import glm;
import spdlog;

#include "example_phase.hpp"

class shapes_phase : public example_phase {
public:
  explicit shapes_phase(auroreengine::window *win) : example_phase(win), simpleRenderer(win->rhi(), extent()) {}

  void passes_changed() override { simpleRenderer.preload(passes()); }
  void resized(auroreengine::rhi::Extent2D size) override { simpleRenderer.set_target_extent(size); }
  void draw(auroreengine::rhi::CommandList &cmd, std::uint32_t) override {
    using vertex = auroreengine::simple_renderer::vertex_data;
    // A sidebar fading out to the right, with a soft left edge.
    simpleRenderer.renderQuad(cmd,
                              std::array{
                                  vertex{{0.75f, 0.0f}, {0.2f, 0.2f, 0.2f, 0.2f}, {0.0f, 0.0f}},
                                  vertex{{0.75f, 1.0f}, {0.2f, 0.2f, 0.2f, 0.2f}, {0.0f, 1.0f}},
                                  vertex{{0.9f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 0.0f}},
                                  vertex{{0.9f, 1.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f}},
                              },
                              auroreengine::simple_renderer::params{std::array{
                                  glm::vec2{0.0f, 0.1f},
                                  glm::vec2{0.0f, 0.0f},
                                  glm::vec2{-0.05f, 0.05f},
                                  glm::vec2{-0.05f, 0.05f},
                              }});
    // A red rectangle with rounded corners.
    simpleRenderer.renderRect(cmd, glm::vec2{0.1f, 0.1f}, glm::vec2{0.25f, 0.2f}, glm::vec4{1.0f, 0.0f, 0.0f, 1.0f},
                              auroreengine::simple_renderer::params{{}, {0.1f, 0.3f, 0.5f, 0.7f}});
  }

private:
  auroreengine::simple_renderer simpleRenderer;
};

int main() {
  return run_example("Simple Renderer Example", "simple-renderer-example",
                     [](auroreengine::window *win) { return new shapes_phase(win); });
}
