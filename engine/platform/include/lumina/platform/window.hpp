#pragma once

#include <cstdint>
#include <string>

namespace lumina::platform {

/// How a window/context should be created. Defaults target the engine's
/// baseline: OpenGL 4.5 Core (Linux, DSA available) with vsync on.
struct WindowDesc {
    int width = 1280;
    int height = 720;
    std::string title = "Lumina";
    int glMajor = 4;
    int glMinor = 5;
    bool vsync = true;
    /// Depth-buffer precision for the default framebuffer. 3D rendering needs
    /// one for depth testing; 24 bits is the standard choice.
    int depthBits = 24;
};

/// Framebuffer size in pixels (may differ from window size under HiDPI). The
/// RHI sets the GL viewport from this, not from the logical window size.
struct FramebufferSize {
    int width = 0;
    int height = 0;
};

/// A GL function-pointer loader: given a GL entry-point name, return its
/// address (or nullptr). This is the ONLY channel by which the RHI's GL loader
/// (glad) reaches the platform's context — it lets rhi/gl load GL without ever
/// including a GLFW header, keeping the platform<->rhi seam clean. GLFW's
/// glfwGetProcAddress has exactly this shape.
using GlProcLoader = void* (*)(const char*);

/// Abstract window + GL context. The GLFW backend implements it; everything
/// above platform depends only on this interface (dependency inversion at the
/// same seam as the RHI). Note: this header includes NO GL and NO GLFW header.
class IWindow {
public:
    virtual ~IWindow() = default;

    /// True once the user/OS has requested the window close.
    virtual bool shouldClose() const = 0;

    /// Pump the OS event queue (keyboard/mouse/resize/close). Call once/frame.
    virtual void pollEvents() = 0;

    /// Present: swap the back buffer to the screen. The RHI's present() routes
    /// here so the app has a single "show the frame" call through the device.
    virtual void swapBuffers() = 0;

    /// Current framebuffer size in pixels.
    virtual FramebufferSize framebufferSize() const = 0;

    /// Enable/disable vsync (swap interval) on the current context.
    virtual void setVSync(bool enabled) = 0;

    /// The GL entry-point loader for this window's context (see GlProcLoader).
    virtual GlProcLoader glProcLoader() const = 0;

    /// Opaque native handle (the GLFWwindow*). Used only by the GL backend to
    /// hand ImGui's platform backend a raw window; nobody else casts it.
    virtual void* nativeHandle() const = 0;
};

} // namespace lumina::platform
