#pragma once

#include "lumina/app/layer.hpp"
#include "lumina/platform/glfw_platform.hpp"
#include "lumina/platform/window.hpp"
#include "lumina/rhi/debug_ui.hpp"
#include "lumina/rhi/device.hpp"
#include "lumina/rhi/types.hpp"

#include <memory>
#include <string>
#include <vector>

namespace lumina::app {

struct EngineConfig {
    platform::WindowDesc window;
    std::string appName = "Lumina";
};

/// Owns and wires the engine subsystems, holds the LayerStack, and runs the
/// main loop.
///
/// This is the "no singletons / explicit ownership" invariant made concrete:
/// the Engine holds each subsystem by value or unique_ptr and injects the
/// lower ones into the higher ones at construction. Member DECLARATION ORDER is
/// load-bearing — it is the initialisation order, and C++ destroys in reverse,
/// which gives correct teardown for free (ImGui shuts down while the GL context
/// and window are still alive; the window and GLFW go last).
class Engine {
public:
    explicit Engine(const EngineConfig& config);
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    /// Push a layer and attach it immediately (onAttach runs now, while the
    /// device is live, so a layer can create GPU resources on attach). Layers
    /// update/render in push order and detach in reverse at shutdown.
    void pushLayer(std::unique_ptr<Layer> layer);

    /// Run until the window is closed, driving the layer stack each frame:
    /// poll input, update(dt), clear, render layers, build+draw the ImGui
    /// overlay, present.
    void run();

    /// The live clear color. Exposed by reference so a layer can edit it
    /// (e.g. an ImGui color picker) and see the change next frame.
    rhi::Rgba& clearColor() { return clearColor_; }
    const rhi::Rgba& clearColor() const { return clearColor_; }

private:
    // Declaration order == init order == reverse of teardown order. Do not
    // reorder: window_ must outlive device_/debugUi_, and platform_ must
    // outlive window_. layers_ is last so it tears down first — though the
    // destructor detaches layers explicitly while device_ is still alive.
    platform::GlfwPlatform platform_;
    std::unique_ptr<platform::IWindow> window_;
    std::unique_ptr<rhi::IDevice> device_;
    std::unique_ptr<rhi::IDebugUi> debugUi_;
    std::vector<std::unique_ptr<Layer>> layers_;

    rhi::Rgba clearColor_{0.10f, 0.12f, 0.15f, 1.0f};
};

} // namespace lumina::app
