#pragma once

#include "lumina/platform/window.hpp"

#include <memory>

namespace lumina::platform {

/// Owns the process-global GLFW library lifetime as an explicit RAII subsystem.
///
/// Why an object and not a hidden init-on-first-use counter: glfwInit /
/// glfwTerminate is process-global state, and Lumina's invariant is that the
/// Engine owns every subsystem explicitly (no singletons, no hidden globals). A
/// file-static refcount would just be a concealed singleton. Modelling it as an
/// owned object makes lifetime deterministic (init in ctor, terminate in dtor,
/// destroyed in reverse order with the rest of the Engine's members) and gives
/// the GLFW error callback and future monitor/gamepad globals a natural home.
///
/// Construct exactly one, own it in the Engine, and create windows from it.
class GlfwPlatform {
public:
    /// Installs the GLFW error callback, then glfwInit(). Aborts (LUM_VERIFY)
    /// if GLFW fails to initialise — there is no useful degraded mode.
    GlfwPlatform();

    /// glfwTerminate(). Destroy after every window it created.
    ~GlfwPlatform();

    // Non-copyable, non-movable: it models a unique process resource.
    GlfwPlatform(const GlfwPlatform&) = delete;
    GlfwPlatform& operator=(const GlfwPlatform&) = delete;
    GlfwPlatform(GlfwPlatform&&) = delete;
    GlfwPlatform& operator=(GlfwPlatform&&) = delete;

    /// Create a window + GL context per the descriptor. Aborts on failure.
    std::unique_ptr<IWindow> createWindow(const WindowDesc& desc);
};

} // namespace lumina::platform
