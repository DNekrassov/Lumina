#pragma once

#include <memory>

namespace lumina::platform {
class IWindow;
}

namespace lumina::rhi {

/// Backend-agnostic handle to the Dear ImGui overlay.
///
/// Why this lives behind the RHI: ImGui has two backend halves — a platform
/// half (imgui_impl_glfw) and a *renderer* half (imgui_impl_opengl3) that
/// issues real GL calls. The renderer half is inherently GL, so per Lumina's
/// quarantine invariant it must sit behind the RHI. The GL implementation
/// (createGlDebugUi) owns BOTH halves; the app only ever calls beginFrame() /
/// render() around its plain ImGui:: widget code (core ImGui is backend-neutral
/// and fine above the RHI).
class IDebugUi {
public:
    virtual ~IDebugUi() = default;

    /// Begin an ImGui frame (runs the platform + renderer NewFrame, then
    /// ImGui::NewFrame). After this, call ImGui:: widget functions.
    virtual void beginFrame() = 0;

    /// Finish the ImGui frame and draw it over the current framebuffer. Call
    /// after building widgets and after IDevice::clear, before IDevice::present.
    virtual void render() = 0;
};

/// Construct the OpenGL/GLFW ImGui overlay bound to `window`. Defined in
/// engine/rhi/backends/gl.
std::unique_ptr<IDebugUi> createGlDebugUi(platform::IWindow& window);

} // namespace lumina::rhi
