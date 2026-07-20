#pragma once

#include "lumina/core/math/mat.hpp"
#include "lumina/core/math/vec.hpp"

#include <cmath>

namespace lumina::core {

inline constexpr float kPi = 3.14159265358979323846f;

constexpr float radians(float degrees) { return degrees * (kPi / 180.0f); }
constexpr float degrees(float radians_) { return radians_ * (180.0f / kPi); }

// --- Model transforms -------------------------------------------------------
// These BUILD a matrix (unlike glm's translate(m, v), which post-multiplies an
// existing one). Compose explicitly: `model = translate(p) * toMat4(q) * scale(s)`
// — read right-to-left, scale is applied first.

constexpr mat4 translate(vec3 t) {
    return mat4{vec4{1, 0, 0, 0}, vec4{0, 1, 0, 0}, vec4{0, 0, 1, 0},
                vec4{t.x, t.y, t.z, 1}};
}

constexpr mat4 scale(vec3 s) {
    return mat4{vec4{s.x, 0, 0, 0}, vec4{0, s.y, 0, 0}, vec4{0, 0, s.z, 0},
                vec4{0, 0, 0, 1}};
}

/// Rotation of `angleRadians` about `axis` (Rodrigues' formula). Equivalent to
/// toMat4(fromAxisAngle(axis, angleRadians)) — the tests assert exactly that.
inline mat4 rotate(float angleRadians, vec3 axis) {
    const vec3 a = normalize(axis);
    const float c = std::cos(angleRadians);
    const float s = std::sin(angleRadians);
    const float t = 1.0f - c;

    return mat4{
        vec4{t * a.x * a.x + c, t * a.x * a.y + s * a.z, t * a.x * a.z - s * a.y,
             0.0f},
        vec4{t * a.x * a.y - s * a.z, t * a.y * a.y + c, t * a.y * a.z + s * a.x,
             0.0f},
        vec4{t * a.x * a.z + s * a.y, t * a.y * a.z - s * a.x, t * a.z * a.z + c,
             0.0f},
        vec4{0.0f, 0.0f, 0.0f, 1.0f}};
}

/// The matrix that correctly transforms NORMALS for a given model matrix.
///
/// Normals are not points — they are directions perpendicular to a surface, and
/// perpendicularity is not preserved by the model matrix under **non-uniform
/// scale**. Squash a sphere flat along Y and its normals must splay *outward*,
/// not squash with the surface. The transform that preserves the perpendicular
/// relationship is the inverse-transpose of the model matrix.
///
/// (For rotation-only or uniformly-scaled transforms this equals the model
/// matrix's rotation part, so it costs nothing to always use it.)
///
/// Returned as a mat4 for upload — GLSL narrows it with `mat3(uNormalMatrix)`.
/// Deliberately not a mat3: a std140 mat3 pads each column to 16 bytes, which
/// is a classic source of silently corrupted uniforms.
inline mat4 normalMatrix(const mat4& model) {
    return transpose(inverseAffine(model));
}

// --- View / projection ------------------------------------------------------

/// Right-handed view matrix looking from `eye` toward `center`.
///
/// It builds an orthonormal basis (right/up/forward) and stores it TRANSPOSED,
/// because a view matrix is the *inverse* of the camera's transform: instead of
/// placing the camera in the world, it moves the world in front of the camera.
inline mat4 lookAt(vec3 eye, vec3 center, vec3 up) {
    const vec3 f = normalize(center - eye); // forward
    const vec3 s = normalize(cross(f, up)); // right
    const vec3 u = cross(s, f);             // true up

    // -f because a right-handed camera looks down its own -Z axis.
    return mat4{vec4{s.x, u.x, -f.x, 0.0f}, vec4{s.y, u.y, -f.y, 0.0f},
                vec4{s.z, u.z, -f.z, 0.0f},
                vec4{-dot(s, eye), -dot(u, eye), dot(f, eye), 1.0f}};
}

/// Right-handed perspective projection mapping depth to OpenGL's [-1, 1] clip
/// range.
///
/// The `w = -z` trick in the third column is what produces perspective: after
/// the GPU's perspective divide (xyz / w), distant geometry is divided by a
/// larger number and therefore shrinks. That divide is the *only* reason a cube
/// looks like a cube rather than a flat hexagon.
inline mat4 perspective(float fovYRadians, float aspect, float nearZ,
                        float farZ) {
    const float f = 1.0f / std::tan(fovYRadians * 0.5f);

    return mat4{vec4{f / aspect, 0.0f, 0.0f, 0.0f}, vec4{0.0f, f, 0.0f, 0.0f},
                vec4{0.0f, 0.0f, (farZ + nearZ) / (nearZ - farZ), -1.0f},
                vec4{0.0f, 0.0f, (2.0f * farZ * nearZ) / (nearZ - farZ), 0.0f}};
}

/// Orthographic projection (no perspective divide effect) — for the 2D overlay
/// pass in M5 and for shadow-map projections later.
constexpr mat4 ortho(float left, float right, float bottom, float top,
                     float nearZ, float farZ) {
    return mat4{
        vec4{2.0f / (right - left), 0.0f, 0.0f, 0.0f},
        vec4{0.0f, 2.0f / (top - bottom), 0.0f, 0.0f},
        vec4{0.0f, 0.0f, -2.0f / (farZ - nearZ), 0.0f},
        vec4{-(right + left) / (right - left), -(top + bottom) / (top - bottom),
             -(farZ + nearZ) / (farZ - nearZ), 1.0f}};
}

} // namespace lumina::core
