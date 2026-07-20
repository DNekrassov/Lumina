#pragma once

#include "lumina/core/math/math.hpp"

#include <cstddef>
#include <vector>

namespace lumina::renderer {

/// A light with no position, only a direction — the sun model. Every point in
/// the scene receives it from the same angle with no falloff.
struct DirectionalLight {
    /// The direction the light TRAVELS (so a sun overhead points downward).
    core::vec3 direction{-0.4f, -1.0f, -0.35f};
    core::vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
    bool enabled = true;
};

/// A light at a position radiating in all directions, attenuating with distance
/// and reaching zero at `range` (so it can be culled/bounded cheaply).
struct PointLight {
    core::vec3 position{0.0f, 0.0f, 0.0f};
    core::vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
    float range = 8.0f;
    bool enabled = true;
};

/// Everything illuminating a frame.
///
/// The point-light count is capped at compile time because the lights UBO is a
/// fixed-size block — the shader declares a fixed array, so the CPU and GPU must
/// agree on its length. Lights beyond the cap are ignored (see clampedPointLightCount).
struct LightSet {
    /// Fixed-size array bound in the lights UBO; also injected into the shader
    /// source so the two can never disagree.
    static constexpr std::size_t kMaxPointLights = 4;

    /// Cheap stand-in for global illumination: a constant term so surfaces
    /// facing away from every light are not pure black.
    core::vec3 ambient{0.05f, 0.05f, 0.06f};

    DirectionalLight directional;
    std::vector<PointLight> pointLights;

    /// How many point lights will actually be uploaded.
    std::size_t clampedPointLightCount() const {
        return pointLights.size() < kMaxPointLights ? pointLights.size()
                                                    : kMaxPointLights;
    }
};

} // namespace lumina::renderer
