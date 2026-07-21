#pragma once

#include "lumina/core/math/math.hpp"
#include "lumina/renderer/camera.hpp"
#include "lumina/renderer/material.hpp" // renderer::ShaderId
#include "lumina/rhi/device.hpp"
#include "lumina/rhi/resources.hpp"
#include "lumina/scene/scene.hpp"

#include <string>

namespace lumina::renderer {
class ForwardRenderer;
}

namespace lumina::editor {

/// Which transform a gizmo drag edits.
enum class GizmoOp { Translate, Rotate, Scale };

/// The in-engine editor shell: a dockspace hosting a Hierarchy tree, an
/// Inspector, and a Viewport that displays the 3D scene rendered into an
/// offscreen render target, with an ImGuizmo overlay on the selected node.
///
/// The editor does NOT render the scene — it owns the viewport render target and
/// tells the host what size to draw at, so it stays independent of any particular
/// renderer. The per-frame contract is:
///
///   1. scene.updateTransforms();              // world matrices for the gizmo
///   2. debugUi.beginFrame();
///   3. editor.draw(scene, camera);            // panels + gizmo + picking; may
///                                             //   edit the scene / selection
///   4. // reflect any edits, then fill the viewport target:
///      scene.updateTransforms();
///      device.beginRenderPass(editor.viewportTarget());
///      device.clear(...); /* renderer draws the scene */ device.endRenderPass();
///   5. device.clear(...); debugUi.render();   // composites the viewport image
///   6. device.present();
///
/// Filling the target in step 4 — AFTER draw() but BEFORE the ImGui render in
/// step 5 — works because draw()'s ImGui::Image only records the texture id; the
/// texture is sampled when the debug UI actually renders. So the panel is sized
/// in step 3 and drawn with this frame's content at zero latency.
class Editor {
public:
    explicit Editor(rhi::IDevice& device);
    ~Editor();

    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;

    /// Lay out the editor for this frame. Call INSIDE the ImGui frame. Sets the
    /// camera's aspect to the viewport, mutates the scene through the inspector
    /// and gizmo, updates the selection, and (via `renderer`) drives the reflected
    /// material inspector and the live shader editor.
    void draw(scene::Scene& scene, renderer::Camera& camera,
              renderer::ForwardRenderer& renderer);

    /// The offscreen target the host should render the scene into this frame,
    /// sized to the viewport panel (see the class contract).
    rhi::RenderTargetHandle viewportTarget() const { return viewportRt_; }

    /// Viewport panel size in pixels — what the host should render at.
    core::vec2 viewportSize() const { return viewportSize_; }

    scene::NodeHandle selected() const { return selected_; }
    void setSelected(scene::NodeHandle handle) { selected_ = handle; }

private:
    /// Arrange the three panels the first time: Hierarchy left, Inspector right,
    /// Viewport filling the centre. `dockspaceId` is really an ImGuiID (unsigned
    /// int), typed loosely here so the header need not include ImGui.
    void buildDefaultLayout(unsigned int dockspaceId);
    void drawHierarchy(scene::Scene& scene);
    void drawHierarchyNode(scene::Scene& scene, scene::NodeHandle handle);
    void drawInspector(scene::Scene& scene, renderer::ForwardRenderer& renderer);
    void drawShaderPanel(scene::Scene& scene,
                         renderer::ForwardRenderer& renderer);
    void drawViewport(scene::Scene& scene, renderer::Camera& camera);

    rhi::IDevice& device_;
    rhi::RenderTargetHandle viewportRt_;
    core::vec2 viewportSize_{1280.0f, 720.0f};

    scene::NodeHandle selected_;
    GizmoOp gizmoOp_ = GizmoOp::Translate;
    bool gizmoWorldSpace_ = false; ///< false = local space, true = world space
    bool layoutInitialized_ = false; ///< default dock layout built on first draw

    // Shader editor panel state.
    std::string shaderSource_;  ///< the editable fragment source
    std::string shaderStatus_;  ///< last compile outcome, shown inline
    renderer::ShaderId shaderPanelShader_ = renderer::kDefaultShader;
    bool shaderPanelLoaded_ = false; ///< source loaded for the current shader

    // A hierarchy drag-drop reparent is recorded here and applied AFTER the tree
    // is walked: setParent() mutates children vectors, which would invalidate the
    // recursion still iterating them.
    scene::NodeHandle reparentChild_;
    scene::NodeHandle reparentTo_;
};

} // namespace lumina::editor
