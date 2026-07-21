// M5 — 2D HUD over the 3D scene.
//
// The last v1 milestone. Everything drawn on top here — text, panels,
// crosshair, bars — comes from the ENGINE's own overlay2d layer, not from Dear
// ImGui. ImGui is a debug tool; this is the thing a game would actually ship.
//
// Two properties to watch:
//   * the HUD stays pinned to its corners when you resize the window (the ortho
//     projection is rebuilt per frame from the framebuffer size), and
//   * the draw-call counter stays far below the quad count, because everything
//     sharing a texture batches into one draw.
//
// ESC quits.

#include "lumina/app/engine.hpp"
#include "lumina/app/layer.hpp"
#include "lumina/assets/instantiate.hpp"
#include "lumina/assets/resource_manager.hpp"
#include "lumina/core/math/math.hpp"
#include "lumina/overlay2d/font.hpp"
#include "lumina/overlay2d/sprite_batch.hpp"
#include "lumina/renderer/camera.hpp"
#include "lumina/renderer/forward_renderer.hpp"
#include "lumina/rhi/device.hpp"
#include "lumina/scene/scene.hpp"

#include <imgui.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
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
using core::vec4;
using scene::NodeHandle;

// ---------------------------------------------------------- 3D scene layer --

std::vector<renderer::Vertex> makeSphereVertices(int rings, int segments);
std::vector<std::uint16_t> makeSphereIndices(int rings, int segments);

/// Minimal version of the M4 scene, purely so the HUD has something to sit over.
class SceneLayer final : public app::Layer {
public:
    void onAttach(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;
        renderer_.emplace(device);

        const auto vertices = makeSphereVertices(16, 24);
        const auto indices = makeSphereIndices(16, 24);
        sphere_ = renderer::createMesh(device, vertices, indices);

        sun_ = addBody("sun", NodeHandle::invalid(), vec3{0, 0, 0}, 1.1f,
                       vec3{1.0f, 0.82f, 0.42f});
        scene::LightAttachment lamp;
        lamp.color = vec3{1.0f, 0.9f, 0.72f};
        lamp.intensity = 0.9f;
        lamp.range = 16.0f;
        scene_.node(sun_)->light = lamp;

        pivot_ = scene_.createNode("pivot", sun_);
        planet_ = addBody("planet", pivot_, vec3{3.6f, 0, 0}, 0.8f,
                          vec3{0.42f, 0.68f, 1.0f});
        moonPivot_ = scene_.createNode("moon_pivot", planet_);
        addBody("moon", moonPivot_, vec3{1.5f, 0, 0}, 0.34f,
                vec3{0.86f, 0.86f, 0.9f});

        model_ = context.resources.loadModel(
            std::string(LUMINA_ASSETS_DIR) + "/models/khronos/CesiumMilkTruck.glb");

        camera_.setPerspective(core::radians(52.0f), 16.0f / 9.0f, 0.05f, 200.0f);
        lights_.ambient = vec3{0.10f, 0.10f, 0.13f};
        lights_.directional.intensity = 0.5f;
    }

    void onUpdate(double dtSeconds) override {
        const auto dt = static_cast<float>(dtSeconds);
        spin(pivot_, dt * 0.5f);
        spin(moonPivot_, dt * 1.6f);
        spin(sun_, dt * 0.2f);
        if (modelRoot_.isValid()) {
            spin(modelRoot_, dt * 0.4f);
        }
        angle_ += dt * 0.15f;
    }

    void onRender(app::LayerContext& context) override {
        if (!modelRoot_.isValid()) {
            if (const assets::Model* m = context.resources.model(model_)) {
                modelRoot_ = assets::instantiateModel(*m, scene_,
                                                      NodeHandle::invalid(),
                                                      "truck");
                scene::Transform t;
                t.position = vec3{4.2f, -1.2f, 0.0f};
                t.scale = vec3{0.55f, 0.55f, 0.55f};
                scene_.setTransform(modelRoot_, t);
            }
        }

        const auto size = context.device.framebufferSize();
        if (size.height > 0) {
            camera_.setAspect(static_cast<float>(size.width) /
                              static_cast<float>(size.height));
        }
        camera_.lookAt(vec3{std::cos(angle_) * 10.0f, 3.2f, std::sin(angle_) * 10.0f},
                       vec3{1.0f, 0.0f, 0.0f});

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

    void onDetach(app::LayerContext& context) override {
        renderer_.reset();
        renderer::destroyMesh(context.device, sphere_);
    }

    std::size_t drawItemCount() const { return drawItems_.size(); }

private:
    void spin(NodeHandle h, float radians) {
        scene_.editTransform(h, [radians](scene::Transform& t) {
            t.rotation = core::normalize(
                core::fromAxisAngle(vec3{0, 1, 0}, radians) * t.rotation);
        });
    }

    NodeHandle addBody(const std::string& name, NodeHandle parent, vec3 offset,
                       float radius, vec3 color) {
        // Anchor carries position only; scale lives on a child so it does not
        // propagate into descendants (the M4 lesson).
        const NodeHandle anchor = scene_.createNode(name, parent);
        scene::Transform at;
        at.position = offset;
        scene_.setTransform(anchor, at);

        const NodeHandle visual = scene_.createNode(name + "_mesh", anchor);
        scene::Transform vt;
        vt.scale = vec3{radius, radius, radius};
        scene_.setTransform(visual, vt);

        scene::MeshAttachment attachment;
        attachment.mesh = sphere_;
        attachment.material = renderer::standardMaterial(color, vec3{1, 1, 1},
                                                         40.0f);
        scene_.node(visual)->mesh = attachment;
        return anchor;
    }

    std::optional<renderer::ForwardRenderer> renderer_;
    scene::Scene scene_;
    renderer::Camera camera_;
    renderer::LightSet lights_;
    std::vector<scene::DrawItem> drawItems_;
    renderer::Mesh sphere_;
    NodeHandle sun_, pivot_, planet_, moonPivot_, modelRoot_;
    assets::ModelHandle model_;
    float angle_ = 0.7f;
};

// ----------------------------------------------------------------- the HUD --

/// Everything here is drawn by the engine's own overlay2d — no ImGui.
class HudLayer final : public app::Layer {
public:
    explicit HudLayer(const SceneLayer& scene) : scene_(scene) {}

    void onAttach(app::LayerContext& context) override {
        batch_.emplace(context.device);
        font_ = overlay2d::Font::loadFromFile(
            context.device,
            std::string(LUMINA_ASSETS_DIR) + "/fonts/DejaVuSansMono.ttf", 18.0f);
        titleFont_ = overlay2d::Font::loadFromFile(
            context.device,
            std::string(LUMINA_ASSETS_DIR) + "/fonts/DejaVuSansMono.ttf", 30.0f);
    }

    void onUpdate(double dtSeconds) override {
        // Smooth the readout: raw per-frame dt jitters too much to read.
        smoothedDt_ = smoothedDt_ * 0.92 + dtSeconds * 0.08;
        time_ += dtSeconds;
    }

    void onRender(app::LayerContext& context) override {
        if (!batch_.has_value() || !font_.has_value()) {
            return;
        }
        const auto size = context.device.framebufferSize();
        const auto width = static_cast<float>(size.width);
        const auto height = static_cast<float>(size.height);

        // Rebuilt every frame from the framebuffer size, which is what keeps
        // the HUD pinned correctly when the window is resized.
        batch_->begin(size.width, size.height);

        const vec4 white{1, 1, 1, 1};
        const vec4 dim{0.75f, 0.80f, 0.88f, 1.0f};
        const vec4 accent{0.45f, 0.85f, 1.0f, 1.0f};

        // --- top-left stats panel (translucent, so the scene shows through) --
        batch_->drawRect(overlay2d::Rect{12, 12, 260, 108},
                         vec4{0.05f, 0.07f, 0.11f, 0.62f});
        batch_->drawRect(overlay2d::Rect{12, 12, 260, 3}, accent);

        char line[128];
        const double fps = smoothedDt_ > 0.0 ? 1.0 / smoothedDt_ : 0.0;
        std::snprintf(line, sizeof(line), "%.1f FPS", fps);
        titleFont_.has_value()
            ? batch_->drawText(*titleFont_, line, vec2{24, 22}, white)
            : batch_->drawText(*font_, line, vec2{24, 22}, white);

        std::snprintf(line, sizeof(line), "%.2f ms/frame", smoothedDt_ * 1000.0);
        batch_->drawText(*font_, line, vec2{24, 58}, dim);

        std::snprintf(line, sizeof(line), "scene draws: %zu",
                      scene_.drawItemCount());
        batch_->drawText(*font_, line, vec2{24, 82}, dim);

        // --- crosshair (four solid quads, no texture) ------------------------
        const float cx = width * 0.5f;
        const float cy = height * 0.5f;
        const vec4 cross{1.0f, 1.0f, 1.0f, 0.55f};
        batch_->drawRect(overlay2d::Rect{cx - 11, cy - 1, 8, 2}, cross);
        batch_->drawRect(overlay2d::Rect{cx + 3, cy - 1, 8, 2}, cross);
        batch_->drawRect(overlay2d::Rect{cx - 1, cy - 11, 2, 8}, cross);
        batch_->drawRect(overlay2d::Rect{cx - 1, cy + 3, 2, 8}, cross);

        // --- an animated bar, bottom-left ------------------------------------
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(time_) * 1.5f);
        batch_->drawRect(overlay2d::Rect{20, height - 44, 220, 18},
                         vec4{0.08f, 0.09f, 0.13f, 0.7f});
        batch_->drawRect(overlay2d::Rect{22, height - 42, 216 * pulse, 14},
                         vec4{0.35f, 0.8f, 0.45f, 0.9f});
        batch_->drawText(*font_, "engine overlay2d - no ImGui here",
                         vec2{20, height - 70}, dim);

        // --- the font atlas itself, bottom-right -----------------------------
        // Handy proof that glyphs really are just textured quads.
        if (showAtlas_) {
            const float atlasSize = 180.0f;
            batch_->drawRect(
                overlay2d::Rect{width - atlasSize - 18, height - atlasSize - 18,
                                atlasSize + 8, atlasSize + 8},
                vec4{0.0f, 0.0f, 0.0f, 0.55f});
            batch_->drawQuad(
                overlay2d::Rect{width - atlasSize - 14, height - atlasSize - 14,
                                atlasSize, atlasSize},
                font_->atlas(), white);
        }

        // --- batching counter, top-right --------------------------------------
        std::snprintf(line, sizeof(line), "%zu quads / %zu draws",
                      batch_->quadCount(), batch_->drawCallCount() + 1);
        const float textWidth = font_->measure(line).x;
        batch_->drawText(*font_, line, vec2{width - textWidth - 20, 20}, accent);

        batch_->end();
        lastQuads_ = batch_->quadCount();
        lastDraws_ = batch_->drawCallCount();
    }

    void onGui() override {
        // Deliberately tiny: the point of this demo is that the HUD above is
        // NOT ImGui. This is only here to toggle things.
        ImGui::Begin("M5 - controls");
        ImGui::Checkbox("show font atlas", &showAtlas_);
        ImGui::Separator();
        ImGui::Text("overlay: %zu quads in %zu draw calls", lastQuads_,
                    lastDraws_);
        ImGui::TextWrapped(
            "Everything on screen except this window is drawn by the engine's "
            "own SpriteBatch. Quads sharing a texture collapse into one draw.");
        ImGui::End();
    }

    void onDetach(app::LayerContext& context) override {
        if (font_.has_value()) {
            font_->destroy(context.device);
        }
        if (titleFont_.has_value()) {
            titleFont_->destroy(context.device);
        }
        batch_.reset();
    }

private:
    const SceneLayer& scene_;
    std::optional<overlay2d::SpriteBatch> batch_;
    std::optional<overlay2d::Font> font_;
    std::optional<overlay2d::Font> titleFont_;
    double smoothedDt_ = 0.016;
    double time_ = 0.0;
    std::size_t lastQuads_ = 0;
    std::size_t lastDraws_ = 0;
    bool showAtlas_ = true;
};

// ------------------------------------------------------- sphere generation --

std::vector<renderer::Vertex> makeSphereVertices(int rings, int segments) {
    std::vector<renderer::Vertex> out;
    for (int r = 0; r <= rings; ++r) {
        const float v = static_cast<float>(r) / static_cast<float>(rings);
        const float phi = v * core::kPi;
        for (int s = 0; s <= segments; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(segments);
            const float theta = u * core::kPi * 2.0f;
            const vec3 n{std::sin(phi) * std::cos(theta), std::cos(phi),
                         std::sin(phi) * std::sin(theta)};
            out.push_back({n * 0.5f, n, vec2{u, v}});
        }
    }
    return out;
}

std::vector<std::uint16_t> makeSphereIndices(int rings, int segments) {
    std::vector<std::uint16_t> out;
    const int stride = segments + 1;
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < segments; ++s) {
            const auto a = static_cast<std::uint16_t>(r * stride + s);
            const auto b = static_cast<std::uint16_t>((r + 1) * stride + s);
            const auto c = static_cast<std::uint16_t>((r + 1) * stride + s + 1);
            const auto d = static_cast<std::uint16_t>(r * stride + s + 1);
            for (std::uint16_t i : {a, b, c, a, c, d}) {
                out.push_back(i);
            }
        }
    }
    return out;
}

} // namespace

int main() {
    lumina::app::EngineConfig config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "Lumina — M5 2D HUD";
    config.appName = "m5_hud";

    lumina::app::Engine engine(config);

    // Push order IS composite order: the scene renders first, the HUD over it.
    // No special case in the engine — just the LayerStack from M1 doing its job.
    auto scene = std::make_unique<SceneLayer>();
    const SceneLayer& sceneRef = *scene;
    engine.pushLayer(std::move(scene));
    engine.pushLayer(std::make_unique<HudLayer>(sceneRef));

    engine.run();
    return 0;
}
