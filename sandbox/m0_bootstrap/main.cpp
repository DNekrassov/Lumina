// M0 — Bootstrap demo.
//
// Proves the platform + RHI init path end to end: a window opens, the RHI GL
// backend clears the framebuffer, and a Dear ImGui overlay draws frame stats on
// top. Notice what this file does NOT include: no GLFW, no glad, no ImGui
// backend headers — only the engine's app surface and core ImGui. All the GL
// lives behind the RHI. ESC closes the window.

#include "lumina/app/engine.hpp"
#include "lumina/app/layer.hpp"

#include <imgui.h>

#include <memory>

namespace {

/// A tiny debug layer: shows frame timing and lets you edit the live clear
/// color. It takes the Engine by reference (constructor injection) purely to
/// reach clearColor() — the same explicit-wiring pattern the subsystems use.
class StatsLayer final : public lumina::app::Layer {
public:
    explicit StatsLayer(lumina::app::Engine& engine) : engine_(engine) {}

    void onUpdate(double dtSeconds) override { dt_ = dtSeconds; }

    void onGui() override {
        ImGui::Begin("Frame Stats");
        ImGui::Text("%.1f FPS", dt_ > 0.0 ? 1.0 / dt_ : 0.0);
        ImGui::Text("%.3f ms/frame", dt_ * 1000.0);
        ImGui::Separator();
        // Writes straight into the engine's live clear color -> next frame.
        ImGui::ColorEdit3("clear color", &engine_.clearColor().r);
        ImGui::End();
    }

private:
    lumina::app::Engine& engine_;
    double dt_ = 0.0;
};

} // namespace

int main() {
    lumina::app::EngineConfig config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "Lumina — M0 Bootstrap";
    config.appName = "m0_bootstrap";

    lumina::app::Engine engine(config);
    engine.pushLayer(std::make_unique<StatsLayer>(engine));
    engine.run();

    return 0;
}
