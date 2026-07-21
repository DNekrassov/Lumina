// M6 — Editor foundation.
//
// The engine's first real tooling: a dockable in-engine editor. The 3D scene is
// rendered into an OFFSCREEN render target and shown in a Viewport panel; a
// Hierarchy tree lists the scene graph; an Inspector edits the selected node;
// clicking an object in the viewport picks it (CPU ray vs bounds); and an
// ImGuizmo overlay translates/rotates/scales it, with the inspector updating
// live. Drag one hierarchy row onto another to reparent it.
//
// This is what the render-target addition to the RHI buys — rendering to a
// texture instead of only the window — and it stays entirely above the RHI: the
// editor drives the GPU through handles, never a GL call. ESC quits.
//
// The scene itself is M4's: a hand-built orbit rig (sun -> planet -> moon) plus
// an instantiated glTF, so there is a real hierarchy to inspect and pose.

#include "lumina/app/engine.hpp"
#include "lumina/app/layer.hpp"
#include "lumina/assets/instantiate.hpp"
#include "lumina/assets/resource_manager.hpp"
#include "lumina/core/math/math.hpp"
#include "lumina/editor/editor.hpp"
#include "lumina/renderer/camera.hpp"
#include "lumina/renderer/forward_renderer.hpp"
#include "lumina/rhi/device.hpp"
#include "lumina/scene/scene.hpp"

#include <imgui.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#ifndef LUMINA_ASSETS_DIR
#define LUMINA_ASSETS_DIR "assets"
#endif

namespace {

using namespace lumina;
using core::vec2;
using core::vec3;
using scene::NodeHandle;

// --- procedural geometry (same UV sphere + checker as M4) -------------------

struct SphereMesh {
    std::vector<renderer::Vertex> vertices;
    std::vector<std::uint16_t> indices;
};

SphereMesh makeSphere(int rings = 16, int segments = 24) {
    SphereMesh out;
    for (int r = 0; r <= rings; ++r) {
        const float v = static_cast<float>(r) / static_cast<float>(rings);
        const float phi = v * core::kPi;
        for (int s = 0; s <= segments; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(segments);
            const float theta = u * core::kPi * 2.0f;
            const vec3 n{std::sin(phi) * std::cos(theta), std::cos(phi),
                         std::sin(phi) * std::sin(theta)};
            out.vertices.push_back({n * 0.5f, n, vec2{u, v}});
        }
    }
    const int stride = segments + 1;
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < segments; ++s) {
            const auto a = static_cast<std::uint16_t>(r * stride + s);
            const auto b = static_cast<std::uint16_t>((r + 1) * stride + s);
            const auto c = static_cast<std::uint16_t>((r + 1) * stride + s + 1);
            const auto d = static_cast<std::uint16_t>(r * stride + s + 1);
            for (std::uint16_t i : {a, b, c, a, c, d}) {
                out.indices.push_back(i);
            }
        }
    }
    return out;
}

std::vector<std::uint32_t> makeCheckerboard(int size, int check) {
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(size * size));
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const bool light = ((x / check) + (y / check)) % 2 == 0;
            pixels[static_cast<std::size_t>(y * size + x)] =
                light ? 0xFFE8E8E8u : 0xFF9C9C9Cu;
        }
    }
    return pixels;
}

class EditorLayer final : public app::Layer {
public:
    void onAttach(app::LayerContext& context) override {
        device_ = &context.device;

        renderer::ShaderPaths paths;
        paths.vertex = std::string(LUMINA_ASSETS_DIR) + "/shaders/standard.vert";
        paths.fragment = std::string(LUMINA_ASSETS_DIR) + "/shaders/standard.frag";
        renderer_.emplace(context.device, paths);

        const SphereMesh sphere = makeSphere();
        sphere_ = renderer::createMesh(context.device, sphere.vertices,
                                       sphere.indices);

        const auto pixels = makeCheckerboard(64, 8);
        rhi::TextureDesc td;
        td.width = 64;
        td.height = 64;
        td.data = pixels.data();
        albedo_ = context.device.createTexture(td);

        buildOrbitRig();

        modelHandle_ = context.resources.loadModel(
            std::string(LUMINA_ASSETS_DIR) + "/models/khronos/CesiumMilkTruck.glb");

        camera_.setPerspective(core::radians(52.0f), 16.0f / 9.0f, 0.05f, 200.0f);
        lights_.ambient = vec3{0.12f, 0.12f, 0.15f};
        lights_.directional.intensity = 0.6f;

        editor_.emplace(context.device);
        editor_->setSelected(sun_); // open with something selected, so the gizmo shows
    }

    void onUpdate(double dtSeconds) override {
        dt_ = dtSeconds;
        if (!playing_) {
            return; // a still scene is easier to select and pose
        }
        const auto dt = static_cast<float>(dtSeconds);
        spinAboutY(planetPivot_, dt * 0.6f);
        spinAboutY(moonPivot_, dt * 1.8f);
        if (modelRoot_.isValid()) {
            spinAboutY(modelRoot_, dt * 0.4f);
        }
    }

    void onRender(app::LayerContext& context) override {
        // Instantiate the async-loaded model as real nodes, once it is ready.
        if (!modelRoot_.isValid()) {
            if (const assets::Model* model = context.resources.model(modelHandle_)) {
                modelRoot_ = assets::instantiateModel(*model, scene_,
                                                      NodeHandle::invalid(), "truck");
                scene::Transform t;
                t.position = vec3{3.6f, -0.9f, 0.0f};
                t.scale = vec3{0.6f, 0.6f, 0.6f};
                scene_.setTransform(modelRoot_, t);
            }
        }
    }

    void onGui() override {
        // 1) Orbit camera from the current controls, BEFORE the editor lays out —
        //    so this frame's gizmo and picking use the current view.
        const vec3 target{1.0f, 0.0f, 0.0f};
        const vec3 eye =
            target + vec3{std::cos(camElevation_) * std::sin(camAzimuth_),
                          std::sin(camElevation_),
                          std::cos(camElevation_) * std::cos(camAzimuth_)} *
                         camDistance_;
        camera_.lookAt(eye, target);

        // 2) The editor: dockspace + Hierarchy + Inspector + Shader + Viewport.
        //    Sizes the viewport render target, sets the camera aspect, applies
        //    gizmo/inspector edits and picking, and drives the reflected material
        //    inspector + live shader editor (hence the renderer).
        editor_->draw(scene_, camera_, *renderer_);

        // 3) Render the scene into the target the editor just sized. Done here,
        //    after draw() but before the debug UI renders, so the viewport image
        //    (which only recorded a texture id) samples this frame's content.
        scene_.updateTransforms();
        drawItems_.clear();
        lights_.pointLights.clear();
        scene_.collect(drawItems_, lights_);

        device_->beginRenderPass(editor_->viewportTarget());
        device_->clear(rhi::Rgba{0.09f, 0.10f, 0.12f, 1.0f});
        renderer_->begin(camera_, lights_);
        for (const scene::DrawItem& item : drawItems_) {
            renderer_->submit(item.mesh, item.material, item.transform);
        }
        renderer_->end();
        device_->endRenderPass();

        drawControls();
    }

    void onDetach(app::LayerContext& context) override {
        editor_.reset(); // frees the viewport render target while the device lives
        renderer_.reset();
        context.device.destroyTexture(albedo_);
        renderer::destroyMesh(context.device, sphere_);
    }

private:
    void drawControls() {
        // Float over the viewport corner, clear of the docked left panel.
        ImGui::SetNextWindowPos(ImVec2(320, 40), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(330, 250), ImGuiCond_FirstUseEver);
        ImGui::Begin("M6 - Controls");
        ImGui::Text("%.1f FPS (%.2f ms)", dt_ > 0.0 ? 1.0 / dt_ : 0.0,
                    dt_ * 1000.0);
        ImGui::Text("%zu nodes | %zu draws", scene_.nodeCount(),
                    drawItems_.size());
        ImGui::Separator();
        ImGui::Checkbox("play animation", &playing_);
        ImGui::SliderFloat("cam azimuth", &camAzimuth_, -core::kPi, core::kPi);
        ImGui::SliderFloat("cam elevation", &camElevation_, -1.2f, 1.2f);
        ImGui::SliderFloat("cam distance", &camDistance_, 4.0f, 24.0f);
        ImGui::Separator();
        if (const scene::Node* n = scene_.node(editor_->selected())) {
            ImGui::Text("selected: %s", n->name.c_str());
        } else {
            ImGui::TextUnformatted("selected: (none)");
        }
        ImGui::TextWrapped(
            "Click an object in the Viewport to select it, then drag the gizmo. "
            "Drag a Hierarchy row onto another to reparent. Panels are dockable.");
        ImGui::End();
    }

    void spinAboutY(NodeHandle handle, float radians) {
        scene_.editTransform(handle, [radians](scene::Transform& t) {
            t.rotation = core::normalize(
                core::fromAxisAngle(vec3{0, 1, 0}, radians) * t.rotation);
        });
    }

    NodeHandle addBody(const std::string& name, NodeHandle parent, vec3 offset,
                       float radius, vec3 color) {
        const NodeHandle anchor = scene_.createNode(name, parent);
        scene::Transform anchorTransform;
        anchorTransform.position = offset;
        scene_.setTransform(anchor, anchorTransform);

        const NodeHandle visual = scene_.createNode(name + "_mesh", anchor);
        scene::Transform visualTransform;
        visualTransform.scale = vec3{radius, radius, radius};
        scene_.setTransform(visual, visualTransform);

        scene::MeshAttachment attachment;
        attachment.mesh = sphere_;
        attachment.material =
            renderer::standardMaterial(color, vec3{1, 1, 1}, 48.0f, albedo_);
        scene_.node(visual)->mesh = attachment;
        return anchor;
    }

    void buildOrbitRig() {
        sun_ = addBody("sun", NodeHandle::invalid(), vec3{0, 0, 0}, 1.2f,
                       vec3{1.0f, 0.85f, 0.45f});
        scene::LightAttachment lamp;
        lamp.color = vec3{1.0f, 0.9f, 0.7f};
        lamp.intensity = 0.9f;
        lamp.range = 14.0f;
        scene_.node(sun_)->light = lamp;

        planetPivot_ = scene_.createNode("planet_pivot", sun_);
        planet_ = addBody("planet", planetPivot_, vec3{3.4f, 0, 0}, 0.85f,
                          vec3{0.4f, 0.65f, 1.0f});

        moonPivot_ = scene_.createNode("moon_pivot", planet_);
        moon_ = addBody("moon", moonPivot_, vec3{1.5f, 0, 0}, 0.35f,
                        vec3{0.85f, 0.85f, 0.88f});
    }

    rhi::IDevice* device_ = nullptr;
    std::optional<renderer::ForwardRenderer> renderer_;
    std::optional<editor::Editor> editor_;

    scene::Scene scene_;
    renderer::Camera camera_;
    renderer::LightSet lights_;
    std::vector<scene::DrawItem> drawItems_;

    renderer::Mesh sphere_;
    rhi::TextureHandle albedo_;

    NodeHandle sun_, planetPivot_, planet_, moonPivot_, moon_;
    NodeHandle modelRoot_;
    assets::ModelHandle modelHandle_;

    float camAzimuth_ = 0.8f;
    float camElevation_ = 0.35f;
    float camDistance_ = 11.0f;
    bool playing_ = false;
    double dt_ = 0.0;
};

} // namespace

int main() {
    lumina::app::EngineConfig config;
    config.window.width = 1440;
    config.window.height = 810;
    config.window.title = "Lumina — M6 Editor";
    config.appName = "m6_editor";

    lumina::app::Engine engine(config);
    engine.pushLayer(std::make_unique<EditorLayer>());
    engine.run();
    return 0;
}
