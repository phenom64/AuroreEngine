#include <cstdint>
#include <future>
#include <vector>

import auroreengine;
import spdlog;

#include "example_phase.hpp"

class image_phase : public example_phase {
public:
  explicit image_phase(auroreengine::window *win)
      : example_phase(win), texture(win->loader->make_texture(64, 64)), imageRenderer(win->rhi(), extent()) {}

  void preload() override {
    phase::preload();
    add_task(load_checkerboard(*loader, texture));
  }
  void passes_changed() override { imageRenderer.preload(passes()); }
  void resized(auroreengine::rhi::Extent2D size) override { imageRenderer.set_target_extent(size); }
  void draw(auroreengine::rhi::CommandList &cmd, std::uint32_t) override {
    if (!texture.loaded) return;
    imageRenderer.renderImage(cmd, texture, 0, 0, 1.0f * static_cast<float>(texture.aspectRatio()), 1.0f);
    imageRenderer.renderImage(cmd, texture, 0.25f, 0.25f, 0.5f * static_cast<float>(texture.aspectRatio()), 0.5f);
  }

private:
  auroreengine::texture texture;
  auroreengine::image_renderer imageRenderer;
};

int main() {
  return run_example("Image Renderer Example", "image-renderer-example",
                     [](auroreengine::window *win) { return new image_phase(win); });
}
