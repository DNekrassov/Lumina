// M7 — Data-driven materials + in-engine shader editor.
//
// The editor from M6, now with materials you author. A material is {a shader} +
// {named parameter values}; the shader's LOOSE uniforms are discovered by
// reflection, so:
//
//   * selecting any object shows its material params as auto-generated widgets
//     (the lit spheres expose uBaseColor / uSpecularColor / uShininess);
//   * the "showpiece" sphere runs an AUTHORED fresnel/rim shader exposing
//     uBaseColor / uRimColor / uRimPower — edit its GLSL live in the Shader
//     panel, press Compile, and it applies (a broken edit keeps the last-good
//     shader and shows the error inline);
//   * you can even edit the built-in lit shader (select a sphere) and watch every
//     lit object update at once.
//
// ESC quits. The scene is M4's orbit rig + glTF, so there is content to inspect.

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
using core::vec4;
using scene::NodeHandle;

// An authored fragment shader: a fresnel/rim effect. Uses the standard vertex
// stage's varyings + the Frame UBO for the view vector, and declares its own
// loose uniforms — which is all reflection needs to build the inspector.
constexpr const char* kFresnelFrag = R"(#version 450 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;

layout(std140, binding = 0) uniform Frame {
    mat4 uViewProj;
    vec4 uCameraPos;
};

// Material parameters — reflected into the inspector as editable widgets.
uniform vec3  uBaseColor;
uniform vec3  uRimColor;
uniform float uRimPower;

out vec4 fragColor;

void main() {
    vec3  N   = normalize(vNormal);
    vec3  V   = normalize(uCameraPos.xyz - vWorldPos);
    float rim = pow(1.0 - max(dot(N, V), 0.0), max(uRimPower, 0.001));
    fragColor = vec4(mix(uBaseColor, uRimColor, rim), 1.0);
}
)";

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

class MaterialsLayer final : public app::Layer {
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
        buildShowpiece(); // the authored-shader object

        modelHandle_ = context.resources.loadModel(
            std::string(LUMINA_ASSETS_DIR) + "/models/khronos/CesiumMilkTruck.glb");

        camera_.setPerspective(core::radians(52.0f), 16.0f / 9.0f, 0.05f, 200.0f);
        lights_.ambient = vec3{0.12f, 0.12f, 0.15f};
        lights_.directional.intensity = 0.6f;

        editor_.emplace(context.device);
        editor_->setSelected(showpiece_); // open on the authored-shader object
    }

    void onUpdate(double dtSeconds) override {
        dt_ = dtSeconds;
        if (!playing_) {
            return;
        }
        const auto dt = static_cast<float>(dtSeconds);
        spinAboutY(planetPivot_, dt * 0.6f);
        spinAboutY(moonPivot_, dt * 1.8f);
        if (modelRoot_.isValid()) {
            spinAboutY(modelRoot_, dt * 0.4f);
        }
    }

    void onRender(app::LayerContext& context) override {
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
        const vec3 target{1.0f, 0.0f, 0.0f};
        const vec3 eye =
            target + vec3{std::cos(camElevation_) * std::sin(camAzimuth_),
                          std::sin(camElevation_),
                          std::cos(camElevation_) * std::cos(camAzimuth_)} *
                         camDistance_;
        camera_.lookAt(eye, target);

        editor_->draw(scene_, camera_, *renderer_);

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
        editor_.reset();
        renderer_.reset();
        context.device.destroyTexture(albedo_);
        renderer::destroyMesh(context.device, sphere_);
    }

private:
    void drawControls() {
        ImGui::SetNextWindowPos(ImVec2(320, 40), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(340, 250), ImGuiCond_FirstUseEver);
        ImGui::Begin("M7 - Controls");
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
        ImGui::TextWrapped(
            "The magenta-rim sphere runs an AUTHORED shader. Select it, edit the "
            "GLSL in the Shader panel, press Compile. Tweak uniforms in the "
            "Inspector. Selecting a lit sphere shows the built-in shader instead.");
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

    // A sphere shaded by the authored fresnel shader, off to one side.
    void buildShowpiece() {
        showpieceShader_ = renderer_->createShaderFromFragment(kFresnelFrag);

        showpiece_ = scene_.createNode("showpiece (authored shader)");
        scene::Transform t;
        t.position = vec3{-3.8f, 1.4f, 2.2f};
        t.scale = vec3{1.6f, 1.6f, 1.6f};
        scene_.setTransform(showpiece_, t);

        scene::MeshAttachment attachment;
        attachment.mesh = sphere_;
        // Reflect the shader's uniforms into params, then seed nice defaults.
        attachment.material = renderer_->makeMaterial(showpieceShader_);
        attachment.material.set("uBaseColor", vec4{0.10f, 0.12f, 0.28f, 0.0f});
        attachment.material.set("uRimColor", vec4{1.0f, 0.25f, 0.85f, 0.0f});
        attachment.material.set("uRimPower", vec4{2.5f, 0.0f, 0.0f, 0.0f});
        scene_.node(showpiece_)->mesh = attachment;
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
    NodeHandle showpiece_;
    renderer::ShaderId showpieceShader_ = renderer::kDefaultShader;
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
    config.window.title = "Lumina — M7 Materials";
    config.appName = "m7_materials";

    lumina::app::Engine engine(config);
    engine.pushLayer(std::make_unique<MaterialsLayer>());
    engine.run();
    return 0;
}
