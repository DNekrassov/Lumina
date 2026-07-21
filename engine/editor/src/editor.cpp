#include "lumina/editor/editor.hpp"

#include "lumina/editor/picking.hpp"
#include "lumina/renderer/forward_renderer.hpp"

// imgui.h MUST precede ImGuizmo.h: ImGuizmo uses ImGui types (ImVec2, ImU32,
// ImDrawList, ...) without including ImGui itself.
#include <imgui.h>
// The DockBuilder API used for the default panel layout lives in the internal
// header. It is stable enough for editor tooling and stays above the RHI.
#include <imgui_internal.h>
// std::string overloads for ImGui::InputText (the shader source editor).
#include <imgui_stdlib.h>

#include <ImGuizmo.h>

#include <algorithm>
#include <cstdint>

namespace lumina::editor {

namespace {

ImGuizmo::OPERATION toGizmoOperation(GizmoOp op) {
    switch (op) {
    case GizmoOp::Translate: return ImGuizmo::TRANSLATE;
    case GizmoOp::Rotate:    return ImGuizmo::ROTATE;
    case GizmoOp::Scale:     return ImGuizmo::SCALE;
    }
    return ImGuizmo::TRANSLATE;
}

/// Render the right widget for a material parameter, editing its value in place.
void drawParamWidget(renderer::MaterialParam& p) {
    const char* label = p.name.c_str();
    switch (p.type) {
    case rhi::UniformType::Float:
        ImGui::DragFloat(label, &p.value.x, 0.01f);
        break;
    case rhi::UniformType::Vec2:
        ImGui::DragFloat2(label, &p.value.x, 0.01f);
        break;
    case rhi::UniformType::Vec3:
        if (p.asColor) {
            ImGui::ColorEdit3(label, &p.value.x);
        } else {
            ImGui::DragFloat3(label, &p.value.x, 0.01f);
        }
        break;
    case rhi::UniformType::Vec4:
        if (p.asColor) {
            ImGui::ColorEdit4(label, &p.value.x);
        } else {
            ImGui::DragFloat4(label, &p.value.x, 0.01f);
        }
        break;
    case rhi::UniformType::Int: {
        int iv = static_cast<int>(p.value.x);
        if (ImGui::DragInt(label, &iv)) {
            p.value.x = static_cast<float>(iv);
        }
        break;
    }
    }
}

/// Add any reflected uniform the material lacks (with a default value), so
/// editing a shader to introduce a uniform makes it appear in the inspector.
/// Existing params keep their values (matched by name).
void reconcileParams(renderer::Material& material,
                     const std::vector<rhi::UniformInfo>& reflected) {
    for (const rhi::UniformInfo& u : reflected) {
        if (material.find(u.name) == nullptr) {
            material.params.push_back(renderer::defaultParamFor(u));
        }
    }
}

} // namespace

Editor::Editor(rhi::IDevice& device) : device_(device) {
    // Opt this ImGui context into docking. Kept here rather than in the shared
    // debug UI so non-editor demos are unaffected — the flag only enables it.
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    rhi::RenderTargetDesc rd;
    rd.width = static_cast<int>(viewportSize_.x);
    rd.height = static_cast<int>(viewportSize_.y);
    rd.depth = true; // the 3D scene pass needs a depth buffer
    viewportRt_ = device_.createRenderTarget(rd);
}

Editor::~Editor() { device_.destroyRenderTarget(viewportRt_); }

void Editor::draw(scene::Scene& scene, renderer::Camera& camera,
                  renderer::ForwardRenderer& renderer) {
    ImGuizmo::BeginFrame();
    // A full-window dockspace so the panels can be arranged, resized and torn.
    const ImGuiID dockspaceId = ImGui::DockSpaceOverViewport();
    if (!layoutInitialized_) {
        layoutInitialized_ = true;
        buildDefaultLayout(dockspaceId);
    }

    drawHierarchy(scene);
    drawInspector(scene, renderer);
    drawShaderPanel(scene, renderer);
    drawViewport(scene, camera);
}

void Editor::buildDefaultLayout(unsigned int dockspaceId) {
    // Start from a clean node covering the viewport, then carve it into a left
    // (Hierarchy), right (Inspector) and central (Viewport) region.
    ImGui::DockBuilderRemoveNode(dockspaceId);
    ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspaceId, ImGui::GetMainViewport()->Size);

    ImGuiID center = dockspaceId;
    const ImGuiID left =
        ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.20f, nullptr, &center);
    const ImGuiID right =
        ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.25f, nullptr, &center);

    ImGui::DockBuilderDockWindow("Hierarchy", left);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("Shader", right); // tabbed with the Inspector
    ImGui::DockBuilderDockWindow("Viewport", center);
    ImGui::DockBuilderFinish(dockspaceId);
}

// --------------------------------------------------------------- hierarchy --

void Editor::drawHierarchy(scene::Scene& scene) {
    reparentChild_ = scene::NodeHandle::invalid();
    reparentTo_ = scene::NodeHandle::invalid();

    ImGui::Begin("Hierarchy");
    for (scene::NodeHandle root : scene.roots()) {
        drawHierarchyNode(scene, root);
    }
    ImGui::End();

    // Apply a pending drag-drop reparent now that the tree walk is done.
    if (reparentChild_.isValid() && reparentChild_ != reparentTo_) {
        scene.setParent(reparentChild_, reparentTo_);
    }
}

void Editor::drawHierarchyNode(scene::Scene& scene, scene::NodeHandle handle) {
    const scene::Node* node = scene.node(handle);
    if (node == nullptr) {
        return;
    }

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
                               ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_DefaultOpen;
    if (node->children.empty()) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (handle == selected_) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    // The handle index is a stable, unique id for this tree node.
    const bool open = ImGui::TreeNodeEx(
        reinterpret_cast<void*>(static_cast<std::uintptr_t>(handle.index)),
        flags, "%s", node->name.empty() ? "(node)" : node->name.c_str());

    // Select on click, but not when the click was only toggling the arrow.
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        selected_ = handle;
    }

    // Drag this node onto another to reparent (applied after the walk).
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload("LUMINA_NODE", &handle, sizeof(handle));
        ImGui::Text("%s", node->name.c_str());
        ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload =
                ImGui::AcceptDragDropPayload("LUMINA_NODE")) {
            reparentChild_ = *static_cast<const scene::NodeHandle*>(payload->Data);
            reparentTo_ = handle;
        }
        ImGui::EndDragDropTarget();
    }

    if (open) {
        // Iterate a COPY of the child list: a drop above may queue a reparent,
        // and children is otherwise read straight from the live node.
        const std::vector<scene::NodeHandle> children = node->children;
        for (scene::NodeHandle child : children) {
            drawHierarchyNode(scene, child);
        }
        ImGui::TreePop();
    }
}

// --------------------------------------------------------------- inspector --

void Editor::drawInspector(scene::Scene& scene,
                           renderer::ForwardRenderer& renderer) {
    ImGui::Begin("Inspector");

    scene::Node* node = scene.node(selected_);
    if (node == nullptr) {
        ImGui::TextUnformatted("No node selected.");
        ImGui::End();
        return;
    }

    ImGui::Text("%s", node->name.empty() ? "(unnamed node)" : node->name.c_str());
    ImGui::Separator();

    // Position and scale are edited numerically; rotation is edited with the
    // gizmo (rotate mode) and shown here read-only as its quaternion.
    scene::Transform t = node->local;
    bool changed = false;
    changed |= ImGui::DragFloat3("Position", &t.position.x, 0.02f);
    changed |= ImGui::DragFloat3("Scale", &t.scale.x, 0.02f, 0.001f, 10000.0f);
    ImGui::Text("Rotation  % .2f  % .2f  % .2f  % .2f", t.rotation.x,
                t.rotation.y, t.rotation.z, t.rotation.w);
    if (changed) {
        scene.setTransform(selected_, t);
    }

    // Material: auto-generated from the shader's reflected loose uniforms. The
    // widgets edit the Material's values in place, so the change is live.
    if (node->mesh.has_value()) {
        ImGui::SeparatorText("Material");
        renderer::Material& material = node->mesh->material;
        reconcileParams(material, renderer.shaderReflection(material.shader));
        ImGui::Text("shader #%u", material.shader);
        for (renderer::MaterialParam& p : material.params) {
            drawParamWidget(p);
        }
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Gizmo");
    int op = static_cast<int>(gizmoOp_);
    ImGui::RadioButton("Translate", &op, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Rotate", &op, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Scale", &op, 2);
    gizmoOp_ = static_cast<GizmoOp>(op);
    ImGui::Checkbox("World space", &gizmoWorldSpace_);

    ImGui::End();
}

// ------------------------------------------------------------- shader panel --

void Editor::drawShaderPanel(scene::Scene& scene,
                             renderer::ForwardRenderer& renderer) {
    ImGui::Begin("Shader");

    scene::Node* node = scene.node(selected_);
    if (node == nullptr || !node->mesh.has_value()) {
        ImGui::TextUnformatted("Select an object to edit its shader.");
        shaderPanelLoaded_ = false;
        ImGui::End();
        return;
    }

    // (Re)load the source into the edit buffer when the selected shader changes,
    // so switching objects shows the right source.
    const renderer::ShaderId sid = node->mesh->material.shader;
    if (!shaderPanelLoaded_ || sid != shaderPanelShader_) {
        shaderSource_ = renderer.shaderFragmentSource(sid);
        shaderPanelShader_ = sid;
        shaderPanelLoaded_ = true;
        shaderStatus_.clear();
    }

    ImGui::Text("Fragment shader #%u", sid);
    ImGui::SameLine();
    if (ImGui::Button("Compile")) {
        // recompileShader keeps the last-good program on failure; the error log
        // comes straight from the GL compile.
        if (renderer.recompileShader(sid, shaderSource_)) {
            shaderStatus_ = "compiled OK";
        } else {
            const std::string log = device_.lastShaderCompileLog();
            shaderStatus_ = log.empty() ? "compile failed" : log;
        }
    }

    // AllowTabInput so GLSL stays indentable. Leaves room for the status line.
    ImGui::InputTextMultiline("##shadersrc", &shaderSource_,
                              ImVec2(-1.0f, -ImGui::GetTextLineHeight() * 6.0f),
                              ImGuiInputTextFlags_AllowTabInput);

    if (shaderStatus_.empty()) {
        ImGui::TextDisabled("Edit, then Compile. A broken shader keeps the last "
                            "working one and shows the error here.");
    } else {
        const bool ok = shaderStatus_ == "compiled OK";
        ImGui::PushStyleColor(ImGuiCol_Text,
                              ok ? ImVec4(0.55f, 0.95f, 0.6f, 1.0f)
                                 : ImVec4(1.0f, 0.5f, 0.4f, 1.0f));
        ImGui::TextWrapped("%s", shaderStatus_.c_str());
        ImGui::PopStyleColor();
    }

    ImGui::End();
}

// ---------------------------------------------------------------- viewport --

void Editor::drawViewport(scene::Scene& scene, renderer::Camera& camera) {
    // No padding: the render-target image fills the panel edge to edge.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("Viewport");

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const int w = std::max(1, static_cast<int>(avail.x));
    const int h = std::max(1, static_cast<int>(avail.y));
    if (w != static_cast<int>(viewportSize_.x) ||
        h != static_cast<int>(viewportSize_.y)) {
        viewportSize_ = {static_cast<float>(w), static_cast<float>(h)};
        device_.resizeRenderTarget(viewportRt_, w, h);
    }
    // Keep the projection matched to the panel so the image never stretches.
    camera.setAspect(static_cast<float>(w) / static_cast<float>(h));

    // Display this frame's render target. The host fills it AFTER draw() but
    // before the ImGui render pass, so the id recorded here samples fresh
    // content. V is flipped: GL textures are bottom-up, ImGui is top-down.
    const rhi::TextureHandle color = device_.renderTargetColor(viewportRt_);
    const auto tex =
        static_cast<ImTextureID>(device_.nativeTextureId(color));
    const ImVec2 imgPos = ImGui::GetCursorScreenPos();
    ImGui::Image(tex, avail, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
    const bool imageHovered = ImGui::IsItemHovered();

    // Gizmo for the current selection (draws over the image).
    bool usingGizmo = false;
    if (scene::Node* node = scene.node(selected_)) {
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(imgPos.x, imgPos.y, avail.x, avail.y);

        core::mat4 model = scene.worldMatrix(selected_);
        const ImGuizmo::MODE mode =
            gizmoWorldSpace_ ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
        if (ImGuizmo::Manipulate(camera.view().data(), camera.projection().data(),
                                 toGizmoOperation(gizmoOp_), mode, &model[0].x)) {
            // ImGuizmo edits a WORLD matrix; convert back to this node's LOCAL
            // transform via the parent's inverse before storing.
            core::mat4 parentWorld = core::mat4::identity();
            if (node->parent.isValid()) {
                parentWorld = scene.worldMatrix(node->parent);
            }
            const core::mat4 local = core::inverseAffine(parentWorld) * model;
            scene.setTransform(selected_, scene::Transform::fromMatrix(local));
        }
        usingGizmo = ImGuizmo::IsUsing();
    }

    // Click to pick — unless the click landed on the gizmo.
    if (imageHovered && !usingGizmo && !ImGuizmo::IsOver() &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const core::vec2 uv{(mouse.x - imgPos.x) / avail.x,
                            (mouse.y - imgPos.y) / avail.y};
        selected_ = pickNode(scene, camera, uv);
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

} // namespace lumina::editor
