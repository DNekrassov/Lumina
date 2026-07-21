// M3b — Async glTF loading.
//
// Scans assets/models/ for .gltf/.glb files and shows a picker. Selecting one
// loads it on a background worker while the frame loop keeps running at full
// rate — the model simply appears when its GPU upload completes. Drop your own
// models into assets/models/ and they show up in the list.
//
// The point to watch: the window stays interactive and the HUD keeps updating
// during a load. Nothing here blocks on I/O. ESC closes the window.

#include "lumina/app/engine.hpp"
#include "lumina/app/layer.hpp"
#include "lumina/assets/resource_manager.hpp"
#include "lumina/core/math/math.hpp"
#include "lumina/renderer/camera.hpp"
#include "lumina/renderer/forward_renderer.hpp"
#include "lumina/renderer/light.hpp"
#include "lumina/rhi/device.hpp"
#include "sandbox/debug_gui.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#ifndef LUMINA_ASSETS_DIR
// Fallback so the file still compiles if built outside CMake.
#define LUMINA_ASSETS_DIR "assets"
#endif

namespace {

using namespace lumina;
using core::vec3;

std::filesystem::path modelsDir() {
    return std::filesystem::path(LUMINA_ASSETS_DIR) / "models";
}

/// Find every model file under the assets directory, RECURSIVELY.
///
/// Recursive on purpose: downloaded models almost always arrive as a folder
/// (`cat.gltf` + `cat.bin` + `textures/`), and that structure has to be kept
/// intact because the .gltf references its buffers and images by relative path.
/// So you drop the whole folder in and it is found.
std::vector<std::filesystem::path> scanModels() {
    std::vector<std::filesystem::path> found;
    const std::filesystem::path dir = modelsDir();

    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) {
        return found;
    }
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        auto ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        if (ext == ".gltf" || ext == ".glb") {
            found.push_back(entry.path());
        }
    }
    std::sort(found.begin(), found.end());
    return found;
}

/// Label a model by its path relative to assets/models/, so two files both
/// named "scene.gltf" in different folders stay distinguishable.
std::string modelLabel(const std::filesystem::path& path) {
    std::error_code ec;
    const auto relative = std::filesystem::relative(path, modelsDir(), ec);
    return ec ? path.filename().string() : relative.string();
}

class ModelLayer final : public app::Layer {
public:
    /// `preselect` optionally names a model to load at startup (matched as a
    /// case-insensitive substring of the path), so the demo can be scripted:
    ///     ./m3b_gltf DamagedHelmet
    explicit ModelLayer(std::string preselect = {})
        : preselect_(std::move(preselect)) {}

    void onAttach(app::LayerContext& context) override {
        renderer_.emplace(context.device);
        available_ = scanModels();

        camera_.setPerspective(core::radians(50.0f), 16.0f / 9.0f, 0.05f, 200.0f);

        // Intensities are budgeted so ambient + directional + both point lights
        // sum to roughly 1.0 on a fully-lit surface. There is no tone mapping,
        // so anything beyond that does not look brighter — it clips to white and
        // erases the albedo texture entirely.
        lights_.ambient = vec3{0.10f, 0.10f, 0.12f};
        lights_.directional.intensity = 0.55f;
        // Two point lights, only FAINTLY tinted (warm / cool). Strongly
        // coloured lights multiply into the albedo and pull a model away from
        // its texture's real colour — a brown cat should still look brown. The
        // tint is kept just strong enough to tell the two lights apart as they
        // orbit. `range` is a placeholder, rescaled to the model in applyModelScale.
        lights_.pointLights.push_back(renderer::PointLight{
            {2.5f, 2.0f, 2.5f}, {1.00f, 0.96f, 0.90f}, 0.45f, 12.0f});
        lights_.pointLights.push_back(renderer::PointLight{
            {-2.5f, 1.5f, -2.0f}, {0.92f, 0.95f, 1.00f}, 0.35f, 12.0f});

        // Load the requested model, else the first one, so there is always
        // something on screen.
        if (!available_.empty()) {
            select(context.resources, findPreselected());
        }
    }

    /// Index of the first model matching `preselect_`, or 0 if none matches.
    int findPreselected() const {
        if (preselect_.empty()) {
            return 0;
        }
        std::string needle = preselect_;
        std::transform(needle.begin(), needle.end(), needle.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        for (std::size_t i = 0; i < available_.size(); ++i) {
            std::string haystack = available_[i].string();
            std::transform(haystack.begin(), haystack.end(), haystack.begin(),
                           [](unsigned char c) { return std::tolower(c); });
            if (haystack.find(needle) != std::string::npos) {
                return static_cast<int>(i);
            }
        }
        return 0;
    }

    void onUpdate(double dtSeconds) override {
        dt_ = dtSeconds;
        const auto dt = static_cast<float>(dtSeconds);

        if (!paused_) {
            angle_ += dt * orbitSpeed_;
        }
        if (spinModel_) {
            // Spin the model itself, composed as a quaternion (M2's pattern):
            // renormalising 4 floats stays well-conditioned over thousands of
            // frames where accumulating into a matrix would drift.
            spin_ = core::normalize(
                core::fromAxisAngle(core::normalize(vec3{0.0f, 1.0f, 0.0f}),
                                    dt * spinSpeed_) *
                spin_);
        }

        if (orbitLights_ && !paused_) {
            lightAngle_ += dt * lightOrbitSpeed_;
            const float radius = lightOrbitRadius_;
            if (lights_.pointLights.size() >= 2) {
                lights_.pointLights[0].position =
                    vec3{std::cos(lightAngle_) * radius, radius * 0.55f,
                         std::sin(lightAngle_) * radius};
                lights_.pointLights[1].position =
                    vec3{std::cos(-lightAngle_ * 0.7f + 2.1f) * radius,
                         radius * 0.35f,
                         std::sin(-lightAngle_ * 0.7f + 2.1f) * radius};
            }
        }
    }

    void onRender(app::LayerContext& context) override {
        // Apply any GUI selection and refresh HUD stats — onRender is the hook
        // that carries a LayerContext, so the bookkeeping lives here.
        sync(context);

        const auto size = context.device.framebufferSize();
        if (size.height > 0) {
            camera_.setAspect(static_cast<float>(size.width) /
                              static_cast<float>(size.height));
        }

        const assets::Model* model = context.resources.model(current_);
        if (model == nullptr) {
            return; // still Pending (or Failed) — the frame still renders
        }

        // Frame the camera on the model's bounds, so any model fills the view
        // regardless of the units it was authored in.
        const vec3 centre = model->boundsCenter();
        const float radius = std::max(model->boundsRadius(), 0.001f);
        const float distance = radius * zoom_;
        camera_.lookAt(centre + vec3{std::cos(angle_) * distance,
                                     radius * height_,
                                     std::sin(angle_) * distance},
                       centre);

        // Fit the lighting to the model's scale — but only ONCE per load, not
        // every frame, or the GUI sliders would be overwritten as fast as you
        // move them.
        if (!scaledForModel_) {
            applyModelScale(radius);
            scaledForModel_ = true;
        }

        // Spin about the model's own centre, not the world origin.
        const core::mat4 transform =
            spinModel_ ? core::translate(centre) * core::toMat4(spin_) *
                             core::translate(-centre)
                       : core::mat4::identity();

        renderer_->begin(camera_, lights_);
        for (const assets::ModelPart& part : model->parts) {
            renderer::Material material = part.material;
            if (overrideShininess_) {
                material.set(renderer::kShininessParam,
                             core::vec4{shininess_, 0.0f, 0.0f, 0.0f});
            }
            renderer_->submit(part.mesh, material, transform * part.worldTransform);
        }
        renderer_->end();
    }

    void onGui() override {
        ImGui::SetNextWindowSize(ImVec2(430, 660), ImGuiCond_FirstUseEver);
        ImGui::Begin("M3b - Async glTF");
        // Reserve room on the right for labels; without this the slider eats
        // ~65% of the width and long labels get clipped.
        ImGui::PushItemWidth(-140.0f);
        ImGui::Text("%.1f FPS (%.3f ms)", dt_ > 0.0 ? 1.0 / dt_ : 0.0,
                    dt_ * 1000.0);

        if (ImGui::CollapsingHeader("Camera & motion",
                                    ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("pause all motion", &paused_);
            ImGui::SliderFloat("orbit speed", &orbitSpeed_, 0.0f, 2.0f);
            // Multiples of the model's bounding radius, so these behave the
            // same whatever scale the model was authored at.
            ImGui::SliderFloat("distance", &zoom_, 1.2f, 8.0f);
            ImGui::SliderFloat("height", &height_, -2.0f, 3.0f);
            if (ImGui::Button("reset view")) {
                orbitSpeed_ = 0.4f;
                zoom_ = 3.0f;
                height_ = 0.8f;
                angle_ = 0.6f;
            }
            ImGui::Checkbox("spin model", &spinModel_);
            if (spinModel_) {
                ImGui::SliderFloat("spin speed", &spinSpeed_, 0.0f, 4.0f);
            }
        }

        if (ImGui::CollapsingHeader("Lighting",
                                    ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("orbit point lights", &orbitLights_);
            if (orbitLights_) {
                ImGui::SliderFloat("light orbit speed", &lightOrbitSpeed_, 0.0f,
                                   3.0f);
            }
            // Shared with m3a: ambient + directional + per-point-light controls.
            // Positions are only editable when the demo is not animating them.
            sandbox::lightControls(lights_, !orbitLights_);
        }


        if (ImGui::CollapsingHeader("Material")) {
            ImGui::TextWrapped(
                "glTF materials are PBR; this engine shades with Blinn-Phong, "
                "so roughness is approximated as a specular exponent. Override "
                "it here to see the effect.");
            ImGui::Checkbox("override shininess", &overrideShininess_);
            if (overrideShininess_) {
                ImGui::SliderFloat("shininess", &shininess_, 2.0f, 256.0f);
            }
        }

        ImGui::SeparatorText("Models in assets/models/");
        if (available_.empty()) {
            ImGui::TextColored(ImVec4(1, 0.6f, 0.3f, 1),
                               "none found — drop a .gltf/.glb there");
        }
        for (std::size_t i = 0; i < available_.size(); ++i) {
            const bool selected = (selectedIndex_ == static_cast<int>(i));
            const std::string label = modelLabel(available_[i]);
            if (ImGui::Selectable(label.c_str(), selected)) {
                pendingSelection_ = static_cast<int>(i);
            }
        }
        if (ImGui::Button("rescan directory")) {
            available_ = scanModels();
        }

        ImGui::Separator();
        ImGui::TextUnformatted(stateText_);
        ImGui::Text("decode: %.1f ms (on the load worker)", decodeMs_);
        ImGui::Text("loads queued: %zu | uploads waiting: %zu", pendingLoads_,
                    pendingUploads_);
        ImGui::TextWrapped(
            "The frame loop never blocks: decoding runs on a worker thread and "
            "GPU uploads are drained on the main thread within a time budget.");
        ImGui::PopItemWidth();
        ImGui::End();
    }

    void onDetach(app::LayerContext& context) override {
        renderer_.reset(); // release pipeline/shader/UBOs before the device dies
        (void)context;
    }

private:
    /// Applies a selection queued from the GUI and refreshes the HUD stats.
    void sync(app::LayerContext& context) {
        if (pendingSelection_ >= 0) {
            select(context.resources, pendingSelection_);
            pendingSelection_ = -1;
        }
        pendingLoads_ = context.resources.pendingLoads();
        pendingUploads_ = context.resources.pendingUploads();
        decodeMs_ = context.resources.modelDecodeMs(current_);

        switch (context.resources.modelState(current_)) {
        case assets::AssetState::Pending:
            stateText_ = "state: LOADING (window stays responsive)";
            break;
        case assets::AssetState::Ready:
            stateText_ = "state: READY";
            break;
        case assets::AssetState::Failed:
            stateText_ = "state: FAILED (see log)";
            break;
        }
    }

    /// Fit light placement and falloff to a model's size.
    ///
    /// Models arrive at wildly different scales (Avocado is ~0.05 units tall,
    /// CesiumMilkTruck ~4). A point light's `range` is where its falloff reaches
    /// zero, so a fixed range means a small model sits deep inside every light
    /// with effectively NO attenuation — several lights then sum well past 1.0
    /// and clip the albedo to flat white. Scaling range with the model keeps the
    /// falloff meaningful whatever the units.
    void applyModelScale(float radius) {
        lightOrbitRadius_ = radius * 2.2f;
        for (renderer::PointLight& light : lights_.pointLights) {
            light.range = radius * 5.0f;
        }
    }

    void select(assets::ResourceManager& resources, int index) {
        if (index < 0 || index >= static_cast<int>(available_.size())) {
            return;
        }
        selectedIndex_ = index;
        scaledForModel_ = false; // refit lights to the new model's scale
        // Returns immediately with a Pending handle; nothing blocks here.
        current_ = resources.loadModel(available_[static_cast<std::size_t>(index)].string());
    }

    std::optional<renderer::ForwardRenderer> renderer_;
    renderer::Camera camera_;
    renderer::LightSet lights_;

    std::vector<std::filesystem::path> available_;
    assets::ModelHandle current_;
    int selectedIndex_ = -1;
    int pendingSelection_ = -1;

    const char* stateText_ = "state: no model selected";
    double decodeMs_ = 0.0;
    std::size_t pendingLoads_ = 0;
    std::size_t pendingUploads_ = 0;

    std::string preselect_;

    // Camera / motion
    float angle_ = 0.6f;
    float orbitSpeed_ = 0.4f;
    float zoom_ = 3.0f;   ///< camera distance, in bounding radii
    float height_ = 0.8f; ///< camera height, in bounding radii
    bool paused_ = false;

    // Model spin
    core::quat spin_ = core::quat::identity();
    bool spinModel_ = false;
    float spinSpeed_ = 0.8f;

    // Light animation
    bool orbitLights_ = true;
    float lightAngle_ = 0.0f;
    float lightOrbitSpeed_ = 0.6f;
    float lightOrbitRadius_ = 3.0f; ///< derived from the model's bounds
    bool scaledForModel_ = false;   ///< lights fitted to the current model yet?

    // Material override
    bool overrideShininess_ = false;
    float shininess_ = 64.0f;

    double dt_ = 0.0;
};

} // namespace

int main(int argc, char** argv) {
    lumina::app::EngineConfig config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "Lumina — M3b Async glTF";
    config.appName = "m3b_gltf";

    // Optional: name a model to open at startup, e.g. `m3b_gltf DamagedHelmet`.
    const std::string preselect = (argc > 1) ? argv[1] : std::string{};

    lumina::app::Engine engine(config);
    engine.pushLayer(std::make_unique<ModelLayer>(preselect));
    engine.run();
    return 0;
}
