// M3a — Lighting & materials.
//
// Several objects drawn through the ForwardRenderer, shaded with Blinn-Phong
// from one directional light plus two orbiting point lights. Geometry is still
// procedural so that anything that looks wrong is unambiguously the *lighting*.
//
// Note what the demo no longer does compared with M2: it writes no shaders,
// creates no pipeline, and issues no draw calls. It builds meshes and materials
// and submits them — the renderer owns the rest. ESC closes the window.

#include "lumina/app/engine.hpp"
#include "lumina/app/layer.hpp"
#include "lumina/core/math/math.hpp"
#include "lumina/renderer/camera.hpp"
#include "lumina/renderer/forward_renderer.hpp"
#include "lumina/renderer/light.hpp"
#include "lumina/renderer/material.hpp"
#include "lumina/renderer/mesh.hpp"
#include "lumina/rhi/device.hpp"

#include <imgui.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace {

using namespace lumina;
using core::vec2;
using core::vec3;

/// Unit cube with per-face normals. 24 vertices, because each corner belongs to
/// three faces with three different normals (and three different UVs).
std::vector<renderer::Vertex> makeCubeVertices() {
    constexpr float h = 0.5f;
    struct Face {
        vec3 normal;
        vec3 corners[4];
    };
    const Face faces[6] = {
        {{0, 0, 1}, {{-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h}}},
        {{0, 0, -1}, {{h, -h, -h}, {-h, -h, -h}, {-h, h, -h}, {h, h, -h}}},
        {{-1, 0, 0}, {{-h, -h, -h}, {-h, -h, h}, {-h, h, h}, {-h, h, -h}}},
        {{1, 0, 0}, {{h, -h, h}, {h, -h, -h}, {h, h, -h}, {h, h, h}}},
        {{0, -1, 0}, {{-h, -h, -h}, {h, -h, -h}, {h, -h, h}, {-h, -h, h}}},
        {{0, 1, 0}, {{-h, h, h}, {h, h, h}, {h, h, -h}, {-h, h, -h}}},
    };
    const vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};

    std::vector<renderer::Vertex> vertices;
    vertices.reserve(24);
    for (const Face& face : faces) {
        for (int i = 0; i < 4; ++i) {
            vertices.push_back({face.corners[i], face.normal, uvs[i]});
        }
    }
    return vertices;
}

std::vector<std::uint16_t> makeCubeIndices() {
    std::vector<std::uint16_t> indices;
    indices.reserve(36);
    for (std::uint16_t face = 0; face < 6; ++face) {
        const auto base = static_cast<std::uint16_t>(face * 4);
        for (std::uint16_t i : {0, 1, 2, 2, 3, 0}) {
            indices.push_back(static_cast<std::uint16_t>(base + i));
        }
    }
    return indices;
}

std::vector<std::uint32_t> makeCheckerboard(int size, int checkPixels) {
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(size * size));
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const bool light = ((x / checkPixels) + (y / checkPixels)) % 2 == 0;
            pixels[static_cast<std::size_t>(y * size + x)] =
                light ? 0xFFE8E8E8u : 0xFF787878u;
        }
    }
    return pixels;
}

class LightingLayer final : public app::Layer {
public:
    void onAttach(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;
        renderer_.emplace(device);

        const auto vertices = makeCubeVertices();
        const auto indices = makeCubeIndices();
        cube_ = renderer::createMesh(device, vertices, indices);

        const auto pixels = makeCheckerboard(64, 8);
        rhi::TextureDesc td;
        td.width = 64;
        td.height = 64;
        td.format = rhi::TextureFormat::RGBA8;
        td.data = pixels.data();
        td.filter = rhi::TextureFilter::Linear;
        albedo_ = device.createTexture(td);

        camera_.setPerspective(core::radians(55.0f), 16.0f / 9.0f, 0.1f, 100.0f);

        // Two point lights with distinct colors so their falloff is easy to see.
        // Intensities are kept modest because there is no tone mapping yet:
        // ambient + directional + two point lights easily sums past 1.0 and
        // clips to white. (Tone mapping is a post-process, staged for later.)
        lights_.pointLights.push_back(
            renderer::PointLight{{2.0f, 1.2f, 2.0f}, {1.0f, 0.55f, 0.25f}, 1.6f, 6.0f});
        lights_.pointLights.push_back(
            renderer::PointLight{{-2.0f, 1.0f, -1.5f}, {0.35f, 0.6f, 1.0f}, 1.6f, 6.0f});

        lights_.directional.intensity = 0.6f;
    }

    void onUpdate(double dtSeconds) override {
        dt_ = dtSeconds;
        time_ += dtSeconds * (paused_ ? 0.0 : 1.0);

        const auto t = static_cast<float>(time_);

        // Spin the centre cube (quaternion composition, as in M2).
        if (!paused_) {
            spin_ = core::normalize(
                core::fromAxisAngle(core::normalize(vec3{0.2f, 1.0f, 0.1f}),
                                    static_cast<float>(dtSeconds) * 0.7f) *
                spin_);
        }

        // Orbit the point lights so attenuation and moving highlights are
        // visible rather than something you have to take on faith.
        if (lights_.pointLights.size() >= 2) {
            lights_.pointLights[0].position =
                vec3{std::cos(t * 0.8f) * 2.6f, 1.3f, std::sin(t * 0.8f) * 2.6f};
            lights_.pointLights[1].position = vec3{
                std::cos(-t * 0.5f + 2.0f) * 2.2f, 0.9f, std::sin(-t * 0.5f + 2.0f) * 2.2f};
        }

        if (orbitCamera_) {
            cameraAngle_ += static_cast<float>(dtSeconds) * 0.25f;
        }
        camera_.lookAt(vec3{std::cos(cameraAngle_) * 6.0f, 3.2f,
                            std::sin(cameraAngle_) * 6.0f},
                       vec3{0.0f, 0.0f, 0.0f});
    }

    void onRender(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;
        const auto size = device.framebufferSize();
        if (size.height > 0) {
            camera_.setAspect(static_cast<float>(size.width) /
                              static_cast<float>(size.height));
        }

        renderer_->begin(camera_, lights_);

        renderer::Material base;
        base.albedo = albedo_;
        base.shininess = shininess_;

        // 1) Floor slab — a broad surface makes point-light falloff obvious.
        renderer::Material floorMat = base;
        floorMat.baseColor = vec3{0.55f, 0.57f, 0.62f};
        floorMat.specularColor = vec3{0.2f, 0.2f, 0.2f};
        renderer_->submit(cube_, floorMat,
                          core::translate({0.0f, -1.3f, 0.0f}) *
                              core::scale({8.0f, 0.2f, 8.0f}));

        // 2) Spinning centre cube.
        renderer::Material centreMat = base;
        centreMat.baseColor = vec3{0.9f, 0.85f, 0.8f};
        renderer_->submit(cube_, centreMat, core::toMat4(spin_));

        // 3) NON-UNIFORMLY scaled pillar — the case that proves the normal
        //    matrix: with a plain model matrix its shading would be visibly wrong.
        renderer::Material pillarMat = base;
        pillarMat.baseColor = vec3{0.85f, 0.45f, 0.45f};
        renderer_->submit(cube_, pillarMat,
                          core::translate({-2.4f, -0.15f, 0.0f}) *
                              core::scale({0.5f, 1.8f, 0.5f}));

        // 4) Tilted glossy cube.
        renderer::Material glossyMat = base;
        glossyMat.baseColor = vec3{0.45f, 0.75f, 0.55f};
        glossyMat.shininess = shininess_ * 4.0f;
        renderer_->submit(cube_, glossyMat,
                          core::translate({2.3f, -0.4f, 0.4f}) *
                              core::rotate(core::radians(35.0f), {0, 1, 0}) *
                              core::scale({0.8f, 0.8f, 0.8f}));

        renderer_->end();
    }

    void onGui() override {
        ImGui::Begin("M3a - Lighting");
        ImGui::Text("%.1f FPS (%.3f ms)", dt_ > 0.0 ? 1.0 / dt_ : 0.0,
                    dt_ * 1000.0);
        ImGui::Checkbox("paused", &paused_);
        ImGui::SameLine();
        ImGui::Checkbox("orbit camera", &orbitCamera_);

        if (ImGui::CollapsingHeader("Ambient / material",
                                    ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::ColorEdit3("ambient", &lights_.ambient.x);
            ImGui::SliderFloat("shininess", &shininess_, 2.0f, 128.0f);
        }

        if (ImGui::CollapsingHeader("Directional light",
                                    ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("enabled##dir", &lights_.directional.enabled);
            ImGui::SliderFloat3("direction", &lights_.directional.direction.x,
                                -1.0f, 1.0f);
            ImGui::ColorEdit3("color##dir", &lights_.directional.color.x);
            ImGui::SliderFloat("intensity##dir", &lights_.directional.intensity,
                               0.0f, 3.0f);
        }

        if (ImGui::CollapsingHeader("Point lights",
                                    ImGuiTreeNodeFlags_DefaultOpen)) {
            for (std::size_t i = 0; i < lights_.pointLights.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                ImGui::Text("point %zu", i);
                ImGui::Checkbox("enabled", &lights_.pointLights[i].enabled);
                ImGui::ColorEdit3("color", &lights_.pointLights[i].color.x);
                ImGui::SliderFloat("intensity", &lights_.pointLights[i].intensity,
                                   0.0f, 8.0f);
                ImGui::SliderFloat("range", &lights_.pointLights[i].range, 0.5f,
                                   20.0f);
                ImGui::PopID();
            }
        }

        ImGui::Separator();
        ImGui::TextUnformatted("4 objects submitted to the render queue");
        ImGui::End();
    }

    void onDetach(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;
        renderer_.reset(); // releases its pipeline/shader/UBOs first
        device.destroyTexture(albedo_);
        renderer::destroyMesh(device, cube_);
    }

private:
    std::optional<renderer::ForwardRenderer> renderer_;
    renderer::Mesh cube_;
    rhi::TextureHandle albedo_;
    renderer::Camera camera_;
    renderer::LightSet lights_;

    core::quat spin_ = core::quat::identity();
    float cameraAngle_ = 0.7f;
    float shininess_ = 32.0f;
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
    config.window.title = "Lumina — M3a Lighting";
    config.appName = "m3a_lighting";

    lumina::app::Engine engine(config);
    engine.pushLayer(std::make_unique<LightingLayer>());
    engine.run();

    return 0;
}
