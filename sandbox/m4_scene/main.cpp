// M4 — Scene graph + shader hot-reload.
//
// Two hierarchies, because they prove different things:
//
//   * a hand-built orbit rig (sun -> planet -> moon). Rotating one node drags
//     its whole subtree — the clearest demonstration of transform propagation.
//   * a loaded glTF instantiated as REAL nodes. Until M4 the loader baked node
//     transforms into vertices; now the hierarchy survives, so a model's parts
//     are individually addressable and re-posable.
//
// And: edit assets/shaders/standard.frag while this runs, save, and the change
// appears without a restart. Break the syntax deliberately and the last working
// shader keeps rendering with the error reported in the HUD. ESC quits.

#include "lumina/app/engine.hpp"
#include "lumina/app/layer.hpp"
#include "lumina/assets/instantiate.hpp"
#include "lumina/assets/resource_manager.hpp"
#include "lumina/core/math/math.hpp"
#include "lumina/renderer/camera.hpp"
#include "lumina/renderer/forward_renderer.hpp"
#include "lumina/rhi/device.hpp"
#include "lumina/scene/scene.hpp"
#include "sandbox/debug_gui.hpp"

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

// --- procedural geometry (a UV sphere reads curvature better than a cube) ---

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

class SceneLayer final : public app::Layer {
public:
    void onAttach(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;

        // Point the renderer at the shader files so edits reload live. With no
        // paths it would silently use the embedded copies instead.
        renderer::ShaderPaths paths;
        paths.vertex = std::string(LUMINA_ASSETS_DIR) + "/shaders/standard.vert";
        paths.fragment = std::string(LUMINA_ASSETS_DIR) + "/shaders/standard.frag";
        renderer_.emplace(device, paths);

        const SphereMesh sphere = makeSphere();
        sphere_ = renderer::createMesh(device, sphere.vertices, sphere.indices);

        const auto pixels = makeCheckerboard(64, 8);
        rhi::TextureDesc td;
        td.width = 64;
        td.height = 64;
        td.format = rhi::TextureFormat::RGBA8;
        td.data = pixels.data();
        albedo_ = device.createTexture(td);

        buildOrbitRig();

        // Instantiate a loaded model as a real node subtree, off to one side.
        modelHandle_ = context.resources.loadModel(
            std::string(LUMINA_ASSETS_DIR) + "/models/khronos/CesiumMilkTruck.glb");

        camera_.setPerspective(core::radians(52.0f), 16.0f / 9.0f, 0.05f, 200.0f);
        lights_.ambient = vec3{0.10f, 0.10f, 0.13f};
        lights_.directional.intensity = 0.55f;
    }

    void onUpdate(double dtSeconds) override {
        dt_ = dtSeconds;
        const auto dt = static_cast<float>(dtSeconds);
        if (paused_) {
            return;
        }
        time_ += dt;

        // Spin only the PIVOTS. Their children hold static local offsets, so
        // everything below follows purely through transform propagation — no
        // per-object orbit maths anywhere in this demo.
        spinAboutY(planetPivot_, dt * planetSpeed_);
        spinAboutY(moonPivot_, dt * moonSpeed_);
        spinAboutY(sun_, dt * 0.25f);
        if (modelRoot_.isValid()) {
            spinAboutY(modelRoot_, dt * modelSpeed_);
        }

        cameraAngle_ += orbitCamera_ ? dt * 0.18f : 0.0f;
    }

    void onRender(app::LayerContext& context) override {
        // A model finishing its async load appears here, once.
        if (!modelRoot_.isValid()) {
            if (const assets::Model* model = context.resources.model(modelHandle_)) {
                modelRoot_ = assets::instantiateModel(*model, scene_,
                                                      NodeHandle::invalid(),
                                                      "truck");
                scene::Transform t;
                t.position = vec3{3.6f, -0.9f, 0.0f};
                t.scale = vec3{0.6f, 0.6f, 0.6f};
                scene_.setTransform(modelRoot_, t);
                modelNodeCount_ = model->nodes.size();
            }
        }

        const auto size = context.device.framebufferSize();
        if (size.height > 0) {
            camera_.setAspect(static_cast<float>(size.width) /
                              static_cast<float>(size.height));
        }
        camera_.lookAt(vec3{std::cos(cameraAngle_) * cameraDistance_, 3.0f,
                            std::sin(cameraAngle_) * cameraDistance_},
                       vec3{1.0f, 0.0f, 0.0f});

        // The whole frame in four lines: settle transforms, gather, draw.
        scene_.updateTransforms();
        drawItems_.clear();
        lights_.pointLights.clear();
        scene_.collect(drawItems_, lights_);

        renderer_->begin(camera_, lights_);
        for (const scene::DrawItem& item : drawItems_) {
            renderer_->submit(item.mesh, item.material, item.transform);
        }
        renderer_->end();
    }

    void onGui() override {
        ImGui::SetNextWindowSize(ImVec2(430, 680), ImGuiCond_FirstUseEver);
        ImGui::Begin("M4 - Scene graph");
        ImGui::PushItemWidth(-140.0f);
        ImGui::Text("%.1f FPS (%.3f ms)", dt_ > 0.0 ? 1.0 / dt_ : 0.0,
                    dt_ * 1000.0);
        ImGui::Text("%zu nodes | %zu draw items", scene_.nodeCount(),
                    drawItems_.size());

        if (ImGui::CollapsingHeader("Hierarchy", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("pause", &paused_);
            ImGui::SameLine();
            ImGui::Checkbox("orbit camera", &orbitCamera_);
            ImGui::SliderFloat("camera distance", &cameraDistance_, 4.0f, 20.0f);
            ImGui::SliderFloat("planet speed", &planetSpeed_, 0.0f, 3.0f);
            ImGui::SliderFloat("moon speed", &moonSpeed_, 0.0f, 6.0f);
            ImGui::SliderFloat("truck spin", &modelSpeed_, 0.0f, 3.0f);
            ImGui::TextWrapped(
                "Only the pivots rotate. Planets and moons hold a fixed local "
                "offset and follow purely through parent propagation.");
        }

        if (ImGui::CollapsingHeader("Node tree", ImGuiTreeNodeFlags_DefaultOpen)) {
            for (NodeHandle root : scene_.roots()) {
                drawNodeTree(root);
            }
        }

        if (selected_.isValid() && scene_.node(selected_) != nullptr) {
            if (ImGui::CollapsingHeader("Selected node",
                                        ImGuiTreeNodeFlags_DefaultOpen)) {
                scene::Node* node = scene_.node(selected_);
                ImGui::Text("%s", node->name.c_str());
                scene::Transform t = node->local;
                bool changed = false;
                changed |= ImGui::SliderFloat3("position", &t.position.x, -6.0f, 6.0f);
                changed |= ImGui::SliderFloat3("scale", &t.scale.x, 0.05f, 3.0f);
                if (changed) {
                    // Watch every descendant follow.
                    scene_.setTransform(selected_, t);
                }
            }
        }

        if (ImGui::CollapsingHeader("Shader hot-reload",
                                    ImGuiTreeNodeFlags_DefaultOpen)) {
            const auto& status = renderer_->reloadStatus();
            const bool failed =
                status.state == renderer::ShaderReloadStatus::State::Failed;
            ImGui::TextColored(failed ? ImVec4(1.0f, 0.45f, 0.35f, 1.0f)
                                      : ImVec4(0.55f, 0.95f, 0.6f, 1.0f),
                               "%s", status.message.c_str());
            ImGui::Text("reloads: %d", status.reloadCount);
            if (ImGui::Button("reload now")) {
                renderer_->reloadShaders();
            }
            ImGui::TextWrapped(
                "Edit assets/shaders/standard.frag and save. A broken shader "
                "keeps the last working one on screen instead of going black.");
        }

        if (ImGui::CollapsingHeader("Lighting")) {
            sandbox::lightControls(lights_, false);
        }

        ImGui::PopItemWidth();
        ImGui::End();
    }

    void onDetach(app::LayerContext& context) override {
        renderer_.reset();
        context.device.destroyTexture(albedo_);
        renderer::destroyMesh(context.device, sphere_);
    }

private:
    void spinAboutY(NodeHandle handle, float radians) {
        scene_.editTransform(handle, [radians](scene::Transform& t) {
            t.rotation = core::normalize(
                core::fromAxisAngle(vec3{0, 1, 0}, radians) * t.rotation);
        });
    }

    /// Add a body as an ANCHOR node plus a scaled mesh child, and return the
    /// anchor.
    ///
    /// The split matters. Scale propagates multiplicatively down a hierarchy, so
    /// if the visual scale sat on the anchor itself, every descendant would
    /// inherit it: parenting a moon under a planet of scale 0.45 would shrink
    /// the moon to 45% AND pull its orbit radius in by the same factor. Keeping
    /// anchors at unit scale means offsets and radii stay in the units you wrote
    /// them in, however deep the tree goes. Standard practice in real scene
    /// graphs, and a genuinely easy trap to fall into.
    NodeHandle addBody(const std::string& name, NodeHandle parent, vec3 offset,
                       float radius, vec3 color) {
        const NodeHandle anchor = scene_.createNode(name, parent);
        scene::Transform anchorTransform;
        anchorTransform.position = offset; // position only — never scale
        scene_.setTransform(anchor, anchorTransform);

        const NodeHandle visual = scene_.createNode(name + "_mesh", anchor);
        scene::Transform visualTransform;
        visualTransform.scale = vec3{radius, radius, radius};
        scene_.setTransform(visual, visualTransform);

        scene::MeshAttachment attachment;
        attachment.mesh = sphere_;
        attachment.material.albedo = albedo_;
        attachment.material.baseColor = color;
        attachment.material.shininess = 48.0f;
        scene_.node(visual)->mesh = attachment;
        return anchor;
    }

    /// sun -> planetPivot -> planet -> moonPivot -> moon
    ///
    /// The pivots carry no geometry; they exist purely to be rotated. This is
    /// the standard way to express an orbit in a scene graph: spin the pivot and
    /// whatever hangs off it sweeps around, with no orbit code per body.
    void buildOrbitRig() {
        sun_ = addBody("sun", NodeHandle::invalid(), vec3{0, 0, 0}, 1.2f,
                       vec3{1.0f, 0.85f, 0.45f});
        // A light on the sun node travels with it.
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

    void drawNodeTree(NodeHandle handle) {
        const scene::Node* node = scene_.node(handle);
        if (node == nullptr) {
            return;
        }
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
                                   ImGuiTreeNodeFlags_DefaultOpen;
        if (node->children.empty()) {
            flags |= ImGuiTreeNodeFlags_Leaf;
        }
        if (handle == selected_) {
            flags |= ImGuiTreeNodeFlags_Selected;
        }

        ImGui::PushID(static_cast<int>(handle.index));
        const bool open = ImGui::TreeNodeEx(
            node->name.empty() ? "node" : node->name.c_str(), flags);
        if (ImGui::IsItemClicked()) {
            selected_ = handle;
        }
        if (open) {
            const std::vector<NodeHandle> children = node->children;
            for (NodeHandle child : children) {
                drawNodeTree(child);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    std::optional<renderer::ForwardRenderer> renderer_;
    scene::Scene scene_;
    renderer::Camera camera_;
    renderer::LightSet lights_;
    std::vector<scene::DrawItem> drawItems_;

    renderer::Mesh sphere_;
    rhi::TextureHandle albedo_;

    NodeHandle sun_, planetPivot_, planet_, moonPivot_, moon_;
    NodeHandle modelRoot_;
    assets::ModelHandle modelHandle_;
    std::size_t modelNodeCount_ = 0;
    NodeHandle selected_;

    float planetSpeed_ = 0.6f;
    float moonSpeed_ = 1.8f;
    float modelSpeed_ = 0.5f;
    float cameraAngle_ = 0.8f;
    float cameraDistance_ = 9.5f;
    bool paused_ = false;
    bool orbitCamera_ = true;
    double time_ = 0.0;
    double dt_ = 0.0;
};

} // namespace

int main() {
    lumina::app::EngineConfig config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "Lumina — M4 Scene Graph";
    config.appName = "m4_scene";

    lumina::app::Engine engine(config);
    engine.pushLayer(std::make_unique<SceneLayer>());
    engine.run();
    return 0;
}
