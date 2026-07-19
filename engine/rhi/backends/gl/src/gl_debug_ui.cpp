#include "lumina/rhi/debug_ui.hpp"

#include "lumina/core/log.hpp"
#include "lumina/platform/window.hpp"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

// GLFWwindow is forward-declared by imgui_impl_glfw.h; we only cast the opaque
// native handle to it, so no GLFW (or GL) header is needed in this file.
struct GLFWwindow;

namespace lumina::rhi {

namespace {

/// GL/GLFW-backed ImGui overlay. Owns both ImGui backend halves so all of
/// ImGui's GL-touching code stays inside engine/rhi/backends/gl.
class GlDebugUi final : public IDebugUi {
public:
    explicit GlDebugUi(platform::IWindow& window) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();

        auto* native = static_cast<GLFWwindow*>(window.nativeHandle());
        // install_callbacks=true: ImGui chains its own GLFW input callbacks.
        ImGui_ImplGlfw_InitForOpenGL(native, /*install_callbacks*/ true);
        // GLSL version string must match the GL 4.5 core context.
        ImGui_ImplOpenGL3_Init("#version 450");

        LUM_LOG_INFO("ImGui overlay initialised (GLFW + OpenGL3 backends)");
    }

    ~GlDebugUi() override {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }

    GlDebugUi(const GlDebugUi&) = delete;
    GlDebugUi& operator=(const GlDebugUi&) = delete;

    void beginFrame() override {
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
    }

    void render() override {
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
};

} // namespace

std::unique_ptr<IDebugUi> createGlDebugUi(platform::IWindow& window) {
    return std::make_unique<GlDebugUi>(window);
}

} // namespace lumina::rhi
