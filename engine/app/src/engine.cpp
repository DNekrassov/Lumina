#include "lumina/app/engine.hpp"

#include "lumina/core/log.hpp"

#include <chrono>

namespace lumina::app {

Engine::Engine(const EngineConfig& config)
    // Member initialisation runs in declaration order: platform_ (glfwInit)
    // first, then the window it creates, then the device and overlay bound to
    // that window. Each lower subsystem is fully constructed before the higher
    // one that depends on it — explicit dependency injection, no globals.
    : platform_(),
      window_(platform_.createWindow(config.window)),
      device_(rhi::createGlDevice(*window_)),
      debugUi_(rhi::createGlDebugUi(*window_)) {
    LUM_LOG_INFO("engine '{}' initialised", config.appName);
}

Engine::~Engine() { LUM_LOG_INFO("engine shutting down"); }

void Engine::run(const std::function<void(const FrameStats&)>& onGui) {
    using clock = std::chrono::steady_clock;
    auto previous = clock::now();

    while (!window_->shouldClose()) {
        // 1) Input: drain the OS event queue (may set shouldClose, e.g. ESC).
        window_->pollEvents();

        // 2) Timing: dt for this frame.
        const auto now = clock::now();
        const double dt = std::chrono::duration<double>(now - previous).count();
        previous = now;
        const FrameStats stats{dt, dt > 0.0 ? 1.0 / dt : 0.0};

        // 3) Build the ImGui frame. Widgets are plain ImGui:: calls supplied by
        //    the caller — no GL, no backend detail leaks up here.
        debugUi_->beginFrame();
        if (onGui) {
            onGui(stats);
        }

        // 4) Render: clear the framebuffer, draw the overlay over it, present.
        device_->beginFrame();
        device_->clear(clearColor_);
        debugUi_->render();
        device_->present();
    }
}

} // namespace lumina::app
