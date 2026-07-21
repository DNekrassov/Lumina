#pragma once

#include "lumina/core/math/math.hpp"
#include "lumina/renderer/camera.hpp"
#include "lumina/scene/scene.hpp"

namespace lumina::editor {

/// A world-space ray: an origin and a unit direction.
struct Ray {
    core::vec3 origin{0.0f, 0.0f, 0.0f};
    core::vec3 direction{0.0f, 0.0f, -1.0f};
};

/// Unproject a viewport coordinate into a world-space ray.
///
/// `uv` is in [0,1] with (0,0) at the TOP-LEFT of the viewport and y growing
/// downward — the same convention the panel and the mouse use. The ray starts at
/// the camera and passes through that pixel. `invViewProj` is
/// `inverse(projection * view)`; `eye` is the camera's world position.
///
/// This is the CPU half of picking: reverse the projection the GPU applied, so a
/// 2D click becomes a 3D ray. Kept free of any GPU/ImGui type so it is pure,
/// value-testable logic.
Ray rayFromViewportUv(core::vec2 uv, const core::mat4& invViewProj,
                      core::vec3 eye);

/// Nearest intersection distance of `ray` with a sphere, or a negative value if
/// the ray does not meet the sphere in front of its origin.
float raySphereHit(const Ray& ray, core::vec3 center, float radius);

/// The nearest mesh-bearing node whose world-space bounding sphere the pick ray
/// through `uv` hits, or an invalid handle on a miss.
///
/// Bounding-sphere, not pixel-precise: it selects whole objects, which is what an
/// editor gizmo operates on. `uv` is TOP-LEFT-origin [0,1] within the viewport,
/// and `camera` must already carry the viewport's aspect ratio (so the ray
/// matches what is on screen). Requires `scene.updateTransforms()` to have run.
scene::NodeHandle pickNode(const scene::Scene& scene,
                           const renderer::Camera& camera, core::vec2 uv);

} // namespace lumina::editor
