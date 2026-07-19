#include "lumina/platform/glfw_platform.hpp"

#include "glfw_window.hpp"
#include "lumina/core/assert.hpp"
#include "lumina/core/log.hpp"

#include <GLFW/glfw3.h>

namespace lumina::platform {

namespace {

/// GLFW reports errors through a global callback rather than return codes.
/// Installing it before glfwInit() means even init-time failures are logged.
void errorCallback(int code, const char* description) {
    LUM_LOG_ERROR("GLFW error {}: {}", code, description);
}

} // namespace

GlfwPlatform::GlfwPlatform() {
    glfwSetErrorCallback(errorCallback);
    LUM_VERIFY(glfwInit() == GLFW_TRUE, "glfwInit failed");
    LUM_LOG_INFO("GLFW initialised ({})", glfwGetVersionString());
}

GlfwPlatform::~GlfwPlatform() {
    glfwTerminate();
    LUM_LOG_INFO("GLFW terminated");
}

std::unique_ptr<IWindow> GlfwPlatform::createWindow(const WindowDesc& desc) {
    return std::make_unique<GlfwWindow>(desc);
}

} // namespace lumina::platform
