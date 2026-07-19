#pragma once

#include "lumina/platform/window.hpp"

// Internal (src-only) header: the concrete GLFW window. Not installed and not
// on the public include path, so nothing above platform can name GlfwWindow —
// callers only ever see IWindow. This is also why the GLFW header stays a
// PRIVATE link/compile dependency of lumina_platform.

struct GLFWwindow; // forward-declared; avoids pulling <GLFW/glfw3.h> into a header

namespace lumina::platform {

class GlfwWindow final : public IWindow {
public:
    explicit GlfwWindow(const WindowDesc& desc);
    ~GlfwWindow() override;

    GlfwWindow(const GlfwWindow&) = delete;
    GlfwWindow& operator=(const GlfwWindow&) = delete;

    bool shouldClose() const override;
    void pollEvents() override;
    void swapBuffers() override;
    FramebufferSize framebufferSize() const override;
    void setVSync(bool enabled) override;
    GlProcLoader glProcLoader() const override;
    void* nativeHandle() const override;

private:
    GLFWwindow* window_ = nullptr;
};

} // namespace lumina::platform
