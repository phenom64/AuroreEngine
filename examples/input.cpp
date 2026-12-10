#include <array>
#include <cstdint>
#include <future>
#include <vector>

import auroreengine;
import glm;
import sdl2;
import spdlog;

#include "example_phase.hpp"

class input_phase : public example_phase, public input::keyboard_handler {
public:
  explicit input_phase(auroreengine::window *win)
      : example_phase(win), texture(win->loader->make_texture(64, 64)),
        fontRenderer{"/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", 64, win->rhi(), extent()},
        imageRenderer(win->rhi(), extent()), simpleRenderer(win->rhi(), extent()) {}

  void preload() override {
    phase::preload();
    add_task(load_checkerboard(*loader, texture));
  }
  void passes_changed() override {
    if (!fontLoaded) {
      add_task(fontRenderer.preload(loader, passes()));
      fontLoaded = true;
    } else {
      fontRenderer.rebuild_pipelines(passes());
    }
    imageRenderer.preload(passes());
    simpleRenderer.preload(passes());
  }
  void resized(auroreengine::rhi::Extent2D size) override {
    fontRenderer.set_target_extent(size);
    imageRenderer.set_target_extent(size);
    simpleRenderer.set_target_extent(size);
  }
  void before_pass(auroreengine::rhi::CommandList &cmd) override { fontRenderer.stage_glyphs(cmd); }
  void draw(auroreengine::rhi::CommandList &cmd, std::uint32_t frame) override {
    auroreengine::gui_renderer gui(cmd, static_cast<int>(frame), extent(), &fontRenderer, &imageRenderer, &simpleRenderer);
    gui.draw_text("Hello World!", 0.0f, 0.0f, 0.1f);
    if (texture.loaded)
      gui.draw_image_sized(texture, x - 0.25f, y - 0.25f, static_cast<int>(gui.frame_size.width / 2), static_cast<int>(gui.frame_size.height / 2));
    using vertex = auroreengine::simple_renderer::vertex_data;
    gui.draw_quad(std::array{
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
    gui.draw_text("Sidebar!", 0.75f, 0.0f, 0.1f);
  }
  // Arrow keys move the image.
  void key_down(sdl::Keysym key) override {
    if (key.sym == sdl::KeyCode::SDLK_UP) y -= 0.01f;
    else if (key.sym == sdl::KeyCode::SDLK_DOWN) y += 0.01f;
    else if (key.sym == sdl::KeyCode::SDLK_LEFT) x -= 0.01f;
    else if (key.sym == sdl::KeyCode::SDLK_RIGHT) x += 0.01f;
  }

private:
  auroreengine::texture texture;
  auroreengine::font_renderer fontRenderer;
  auroreengine::image_renderer imageRenderer;
  auroreengine::simple_renderer simpleRenderer;
  bool fontLoaded{false};
  float x = 0.5f;
  float y = 0.5f;
};

int main() {
  spdlog::set_level(spdlog::level::debug);
  auroreengine::window_config config;
  config.title = "Input Example";
  config.name = "input-example";
  auroreengine::window window{config};
  window.init();
  auto *phase = new input_phase(&window);
  window.set_phase(phase, phase);
  window.loop();
}
