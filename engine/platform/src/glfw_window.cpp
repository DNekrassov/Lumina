#include "glfw_window.hpp"

#include "lumina/core/assert.hpp"
#include "lumina/core/log.hpp"

#include <GLFW/glfw3.h>

namespace lumina::platform {

namespace {

/// Adapts glfwGetProcAddress to our GlProcLoader signature. glfwGetProcAddress
/// returns GLFWglproc (void(*)()); we expose void*. Going through this thunk
/// avoids a function-pointer-type cast and keeps the shape exact.
void* glProcAddressThunk(const char* name) {
    return reinterpret_cast<void*>(glfwGetProcAddress(name));
}

/// Minimal input for M0: ESC requests close. Real input handling arrives later.
void keyCallback(GLFWwindow* window, int key, int /*scancode*/, int action,
                 int /*mods*/) {
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    }
}

} // namespace

GlfwWindow::GlfwWindow(const WindowDesc& desc) {
    // Context hints must be set before window creation.
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, desc.glMajor);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, desc.glMinor);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    // Request a debug context so the RHI can install glDebugMessageCallback and
    // surface GL errors as logs. Cheap at this scope; can be gated to debug
    // builds later if the overhead ever matters.
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
    // Ask explicitly for a depth buffer rather than relying on GLFW's default —
    // without one, depth testing silently does nothing and 3D geometry draws in
    // submission order.
    glfwWindowHint(GLFW_DEPTH_BITS, desc.depthBits);

    window_ = glfwCreateWindow(desc.width, desc.height, desc.title.c_str(),
                               /*monitor*/ nullptr, /*share*/ nullptr);
    LUM_VERIFY(window_ != nullptr, "glfwCreateWindow failed — no GL 4.5 context?");

    glfwMakeContextCurrent(window_);
    glfwSetWindowUserPointer(window_, this);
    glfwSetKeyCallback(window_, keyCallback);
    setVSync(desc.vsync);

    LUM_LOG_INFO("window created: {}x{} \"{}\" (GL {}.{} core)", desc.width,
                 desc.height, desc.title, desc.glMajor, desc.glMinor);
}

GlfwWindow::~GlfwWindow() {
    if (window_) {
        glfwDestroyWindow(window_);
    }
}

bool GlfwWindow::shouldClose() const {
    return glfwWindowShouldClose(window_) != 0;
}

void GlfwWindow::pollEvents() { glfwPollEvents(); }

void GlfwWindow::swapBuffers() { glfwSwapBuffers(window_); }

FramebufferSize GlfwWindow::framebufferSize() const {
    FramebufferSize size;
    glfwGetFramebufferSize(window_, &size.width, &size.height);
    return size;
}

void GlfwWindow::setVSync(bool enabled) {
    // Assumes this window's context is current (it is, post-construction).
    glfwSwapInterval(enabled ? 1 : 0);
}

GlProcLoader GlfwWindow::glProcLoader() const { return &glProcAddressThunk; }

void* GlfwWindow::nativeHandle() const { return window_; }

} // namespace lumina::platform
