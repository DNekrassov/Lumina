#pragma once

#include "lumina/core/math/math.hpp"

namespace lumina::renderer {

/// A perspective camera: owns the view and projection matrices and the
/// parameters they derive from.
///
/// Two matrices, two distinct jobs:
///   - **view** moves the world in front of the camera (it is the inverse of
///     the camera's own transform).
///   - **projection** applies perspective and maps the visible frustum into
///     clip space.
/// Their product `projection * view` is what every draw needs, so it is cached.
///
/// Matrices are recomputed **lazily**: setters only mark dirty flags, and the
/// accessors rebuild on demand. That keeps a per-frame `setAspect()` free when
/// nothing actually changed, and it's the same dirty-flag pattern the scene
/// graph will use for world transforms.
class Camera {
public:
    Camera() = default;

    /// Perspective parameters. `fovYRadians` is the VERTICAL field of view;
    /// horizontal extent follows from the aspect ratio.
    void setPerspective(float fovYRadians, float aspect, float nearZ,
                        float farZ);

    /// Update just the aspect ratio (cheap no-op if unchanged) — call each
    /// frame from the framebuffer size so the image never stretches on resize.
    void setAspect(float aspect);

    /// Place the camera: look from `eye` toward `target`.
    void lookAt(core::vec3 eye, core::vec3 target,
                core::vec3 up = core::vec3{0.0f, 1.0f, 0.0f});

    const core::mat4& view() const;
    const core::mat4& projection() const;
    /// projection * view — the matrix a vertex shader multiplies world-space
    /// positions by.
    const core::mat4& viewProjection() const;

    core::vec3 position() const { return eye_; }
    float aspect() const { return aspect_; }

private:
    void recompute() const;

    // Projection parameters.
    float fovY_ = core::radians(60.0f);
    float aspect_ = 16.0f / 9.0f;
    float near_ = 0.1f;
    float far_ = 100.0f;

    // View parameters.
    core::vec3 eye_{0.0f, 0.0f, 3.0f};
    core::vec3 target_{0.0f, 0.0f, 0.0f};
    core::vec3 up_{0.0f, 1.0f, 0.0f};

    // Lazily rebuilt cache. `mutable` so the const accessors can refresh it.
    mutable core::mat4 view_{};
    mutable core::mat4 projection_{};
    mutable core::mat4 viewProjection_{};
    mutable bool dirty_ = true;
};

} // namespace lumina::renderer
