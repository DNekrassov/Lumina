// M0 — Bootstrap demo.
//
// Proves the platform + RHI init path end to end: a window opens, the RHI GL
// backend clears the framebuffer, and a Dear ImGui overlay draws frame stats on
// top. Notice what this file does NOT include: no GLFW, no glad, no ImGui
// backend headers — only the engine's app surface and core ImGui. All the GL
// lives behind the RHI. ESC closes the window.

#include "lumina/app/engine.hpp"

#include <imgui.h>

int main() {
    lumina::app::EngineConfig config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "Lumina — M0 Bootstrap";
    config.appName = "m0_bootstrap";

    lumina::app::Engine engine(config);

    // The GUI callback is M0's stand-in for a LayerStack: the engine owns the
    // loop and calls this each frame to build the overlay. These are plain
    // ImGui:: calls — backend-agnostic, no GL in sight.
    engine.run([&engine](const lumina::app::FrameStats& stats) {
        ImGui::Begin("Frame Stats");
        ImGui::Text("%.1f FPS", stats.fps);
        ImGui::Text("%.3f ms/frame", stats.dtSeconds * 1000.0);
        ImGui::Separator();
        // Editing this writes straight into the engine's live clear color, so
        // the change shows up on the very next frame — a tiny proof that the
        // full poll -> clear -> overlay -> present loop is wired correctly.
        ImGui::ColorEdit3("clear color", &engine.clearColor().r);
        ImGui::End();
    });

    return 0;
}
