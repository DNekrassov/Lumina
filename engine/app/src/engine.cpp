#include "lumina/app/engine.hpp"

#include "lumina/core/log.hpp"

#include <chrono>

namespace lumina::app {

namespace {

/// Wall-clock milliseconds per frame allowed for turning decoded assets into
/// GPU resources. Small on purpose: a burst of finished loads must not stall a
/// frame, so leftovers simply roll over to the next one.
constexpr double kUploadBudgetMs = 2.0;

} // namespace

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

Engine::~Engine() {
    // Detach layers in reverse push order while device_/window_ are still alive,
    // so onDetach can safely release GPU resources.
    LayerContext context{*device_, resources_};
    for (auto it = layers_.rbegin(); it != layers_.rend(); ++it) {
        (*it)->onDetach(context);
    }
    layers_.clear();

    // Then release everything the asset manager still owns — also while the
    // device lives. (Its own destructor only stops the worker; it cannot free
    // GPU objects without a device.)
    resources_.destroyAll(*device_);

    LUM_LOG_INFO("engine shutting down");
}

void Engine::pushLayer(std::unique_ptr<Layer> layer) {
    LayerContext context{*device_, resources_};
    layer->onAttach(context);
    layers_.push_back(std::move(layer));
}

void Engine::run() {
    using clock = std::chrono::steady_clock;
    auto previous = clock::now();

    while (!window_->shouldClose()) {
        // 1) Input: drain the OS event queue (may set shouldClose, e.g. ESC).
        window_->pollEvents();

        // 2) Timing: dt for this frame.
        const auto now = clock::now();
        const double dt = std::chrono::duration<double>(now - previous).count();
        previous = now;

        // 3) Begin the ImGui frame, then update layer logic.
        debugUi_->beginFrame();
        for (auto& layer : layers_) {
            layer->onUpdate(dt);
        }

        // 4) Turn assets finished on the load worker into GPU resources. This
        //    is the ONLY place that happens — the worker never touches GL.
        //    Time-budgeted so a burst of completions cannot hitch the frame.
        lastFrameUploads_ = resources_.drainUploads(*device_, kUploadBudgetMs);

        // 5) Render: clear, let layers draw 3D over it, let layers build ImGui,
        //    then draw the overlay on top, and present.
        LayerContext context{*device_, resources_};
        device_->beginFrame();
        device_->clear(clearColor_);
        for (auto& layer : layers_) {
            layer->onRender(context);
        }
        for (auto& layer : layers_) {
            layer->onGui();
        }
        debugUi_->render();
        device_->present();
    }
}

} // namespace lumina::app
