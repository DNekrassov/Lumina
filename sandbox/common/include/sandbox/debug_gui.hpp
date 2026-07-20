#pragma once

#include "lumina/renderer/light.hpp"

#include <imgui.h>

#include <cstddef>

// Shared ImGui panels for the sandbox demos. This lives in sandbox/ rather than
// in the engine on purpose: it is demo tooling, and pulling it into a library
// would couple an engine module to ImGui for no reason. More than one demo edits
// the same LightSet, so the panel is factored out rather than copy-pasted.

namespace sandbox {

/// Editor for a directional light.
inline void directionalLightControls(lumina::renderer::DirectionalLight& light) {
    ImGui::SeparatorText("directional");
    ImGui::Checkbox("enabled##dir", &light.enabled);
    // The direction the light TRAVELS, so pointing it down lights things from
    // above. Not normalised here — the shader does that.
    ImGui::SliderFloat3("direction", &light.direction.x, -1.0f, 1.0f);
    ImGui::ColorEdit3("color##dir", &light.color.x);
    ImGui::SliderFloat("intensity##dir", &light.intensity, 0.0f, 4.0f);
}

/// Editor for the point lights in a set. `editPositions` is false when the demo
/// animates them, since sliders fighting an animation is just confusing.
inline void pointLightControls(lumina::renderer::LightSet& lights,
                               bool editPositions) {
    for (std::size_t i = 0; i < lights.pointLights.size(); ++i) {
        lumina::renderer::PointLight& light = lights.pointLights[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::SeparatorText(i == 0 ? "point light 0" : "point light 1");
        ImGui::Checkbox("enabled", &light.enabled);
        ImGui::ColorEdit3("color", &light.color.x);
        ImGui::SliderFloat("intensity", &light.intensity, 0.0f, 8.0f);
        // Range is where the falloff reaches exactly zero, which is what makes
        // a point light's influence bounded.
        ImGui::SliderFloat("range", &light.range, 0.5f, 40.0f);
        if (editPositions) {
            ImGui::SliderFloat3("position", &light.position.x, -20.0f, 20.0f);
        }
        ImGui::PopID();
    }
}

/// The whole lighting panel: ambient + directional + point lights.
///
/// There is no tone mapping, so the sum of ambient + directional + point
/// contributions should stay near 1.0 on a fully-lit surface: beyond that the
/// result clips to flat white and the albedo texture stops being visible.
inline void lightControls(lumina::renderer::LightSet& lights,
                          bool editPointPositions = false) {
    ImGui::ColorEdit3("ambient", &lights.ambient.x);
    directionalLightControls(lights.directional);
    pointLightControls(lights, editPointPositions);
}


} // namespace sandbox
