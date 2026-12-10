#pragma once
// Shared by the examples; include after `import auroreengine;`.
//
// A phase that draws straight into the window: one present pass per frame,
// recreated with the swapchain. Renderers compile their pipelines against
// passes() and are told when that pass changes (a new sample count or
// format); a plain resize keeps the pass and every pipeline.
class example_phase : public auroreengine::phase {
public:
  using auroreengine::phase::phase;

protected:
  auroreengine::rhi::ClearValue clear = auroreengine::rhi::ClearValue::rgba(0.0f, 0.0f, 0.0f, 1.0f);

  [[nodiscard]] auroreengine::rhi::Extent2D extent() const {
    return {win->swapchainExtent.width, win->swapchainExtent.height};
  }
  [[nodiscard]] std::vector<auroreengine::rhi::PassRef> passes() const { return {present.pass()}; }

  // Pipelines must be (re)built for passes().
  virtual void passes_changed() {}
  // The window's size, on start and after every resize.
  virtual void resized(auroreengine::rhi::Extent2D) {}
  // Work recorded before the pass (uploads, glyph staging).
  virtual void before_pass(auroreengine::rhi::CommandList &) {}
  // Drawing inside the window's pass.
  virtual void draw(auroreengine::rhi::CommandList &, std::uint32_t) {}

  void prepare_frames(std::uint32_t) override {
    const auto before = present ? present.pass() : auroreengine::rhi::PassRef{};
    present = create_present_target({.samples = win->config.sampleCount, .debug_name = "Example"},
                                    present ? &present : nullptr);
    resized(extent());
    if (!(present.pass() == before)) passes_changed();
  }
  void render_frame(auroreengine::rhi::CommandList &cmd, std::uint32_t frame) override {
    before_pass(cmd);
    cmd.begin_pass(present, frame, clear);
    draw(cmd, frame);
    cmd.end_pass();
  }

private:
  auroreengine::rhi::PresentTarget present;
};

// A 64x64 checkerboard standing in for an image asset.
inline std::future<void> load_checkerboard(auroreengine::resource_loader &loader, auroreengine::texture &texture) {
  return loader.loadTexture(&texture, auroreengine::LoaderFunction{[](std::uint8_t *pixels, std::size_t size) {
    for (std::size_t i = 0; i + 3 < size && i < 64 * 64 * 4; i += 4) {
      const auto x = (i / 4) % 64, y = (i / 4) / 64;
      const bool light = ((x / 8) + (y / 8)) % 2 == 0;
      pixels[i] = light ? 230 : 40;
      pixels[i + 1] = light ? 180 : 60;
      pixels[i + 2] = light ? 60 : 120;
      pixels[i + 3] = 255;
    }
  }});
}

inline int run_example(const char *title, const char *name, auto make_phase) {
  spdlog::set_level(spdlog::level::debug);
  auroreengine::window_config config;
  config.title = title;
  config.name = name;
  auroreengine::window window{config};
  window.init();
  window.set_phase(make_phase(&window));
  window.loop();
  return 0;
}
