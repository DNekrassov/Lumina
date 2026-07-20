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

        lights_.ambient = vec3{0.08f, 0.08f, 0.10f};
        lights_.directional.intensity = 0.9f;
        lights_.pointLights.push_back(renderer::PointLight{
            {2.5f, 2.0f, 2.5f}, {1.0f, 0.85f, 0.6f}, 1.4f, 12.0f});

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
        if (!paused_) {
            angle_ += static_cast<float>(dtSeconds) * 0.4f;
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
        const float distance = radius * 3.0f;
        camera_.lookAt(centre + vec3{std::cos(angle_) * distance,
                                     radius * 0.8f,
                                     std::sin(angle_) * distance},
                       centre);

        renderer_->begin(camera_, lights_);
        for (const assets::ModelPart& part : model->parts) {
            renderer_->submit(part.mesh, part.material, core::mat4::identity());
        }
        renderer_->end();
    }

    void onGui() override {
        ImGui::Begin("M3b - Async glTF");
        ImGui::Text("%.1f FPS (%.3f ms)", dt_ > 0.0 ? 1.0 / dt_ : 0.0,
                    dt_ * 1000.0);
        ImGui::Checkbox("pause orbit", &paused_);
        ImGui::Separator();

        ImGui::TextUnformatted("Models in assets/models/:");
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

    void select(assets::ResourceManager& resources, int index) {
        if (index < 0 || index >= static_cast<int>(available_.size())) {
            return;
        }
        selectedIndex_ = index;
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
    float angle_ = 0.6f;
    bool paused_ = false;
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
