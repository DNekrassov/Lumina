#pragma once

#include "lumina/platform/glfw_platform.hpp"
#include "lumina/platform/window.hpp"
#include "lumina/rhi/debug_ui.hpp"
#include "lumina/rhi/device.hpp"
#include "lumina/rhi/types.hpp"

#include <functional>
#include <memory>
#include <string>

namespace lumina::app {

struct EngineConfig {
    platform::WindowDesc window;
    std::string appName = "Lumina";
};

/// Per-frame timing handed to the GUI callback each frame.
struct FrameStats {
    double dtSeconds = 0.0; ///< time since the previous frame
    double fps = 0.0;       ///< instantaneous 1/dt
};

/// Owns and wires the engine subsystems, and runs the main loop.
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

    /// Run until the window is closed. Each frame: poll input, compute dt, let
    /// `onGui` build ImGui widgets, then clear + draw the overlay + present.
    /// (`onGui` is M0's stand-in for the LayerStack, which arrives in M1+.)
    void run(const std::function<void(const FrameStats&)>& onGui);

    /// The live clear color. Exposed by reference so a demo/overlay can edit it
    /// (e.g. an ImGui color picker) and see the change next frame.
    rhi::Rgba& clearColor() { return clearColor_; }
    const rhi::Rgba& clearColor() const { return clearColor_; }

private:
    // Declaration order == init order == reverse of teardown order. Do not
    // reorder: window_ must outlive device_/debugUi_, and platform_ must
    // outlive window_.
    platform::GlfwPlatform platform_;
    std::unique_ptr<platform::IWindow> window_;
    std::unique_ptr<rhi::IDevice> device_;
    std::unique_ptr<rhi::IDebugUi> debugUi_;

    rhi::Rgba clearColor_{0.10f, 0.12f, 0.15f, 1.0f};
};

} // namespace lumina::app
