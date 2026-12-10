#include <cstdint>
#include <future>
#include <vector>

import auroreengine;
import spdlog;

#include "example_phase.hpp"

class text_phase : public example_phase {
public:
  explicit text_phase(auroreengine::window *win)
      : example_phase(win),
        fontRenderer{"/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", 64, win->rhi(), extent()} {}

  void preload() override {
    phase::preload();
    clear = auroreengine::rhi::ClearValue::rgba(0.0f, 0.0f, 0.0f, 0.0f);
  }
  void passes_changed() override {
    // The first time also loads the glyph atlas.
    if (!loaded) {
      add_task(fontRenderer.preload(loader, passes()));
      loaded = true;
    } else {
      fontRenderer.rebuild_pipelines(passes());
    }
  }
  void resized(auroreengine::rhi::Extent2D size) override { fontRenderer.set_target_extent(size); }
  void before_pass(auroreengine::rhi::CommandList &cmd) override { fontRenderer.stage_glyphs(cmd); }
  void draw(auroreengine::rhi::CommandList &cmd, std::uint32_t) override {
    fontRenderer.renderText(cmd, "Hello World!", 0.0f, 0.0f, 0.1f);
    fontRenderer.renderText(cmd, "Goodbye\nWorld!", 0.0f, 0.1f, 0.1f);
  }

private:
  auroreengine::font_renderer fontRenderer;
  bool loaded{false};
};

int main() {
  return run_example("Font Renderer Example", "font-renderer-example",
                     [](auroreengine::window *win) { return new text_phase(win); });
}
