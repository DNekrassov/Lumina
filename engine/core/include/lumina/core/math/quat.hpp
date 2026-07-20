#pragma once

#include "lumina/core/math/mat.hpp"
#include "lumina/core/math/vec.hpp"

#include <cmath>

namespace lumina::core {

/// A rotation quaternion, stored (x, y, z, w) with `w` the scalar part.
///
/// Why quaternions rather than Euler angles or raw matrices for *storing*
/// orientation:
///  - No gimbal lock (Euler angles lose a degree of freedom at poles).
///  - Composition is 16 multiplies instead of 64, and repeated composition
///    stays well-conditioned — renormalising 4 floats beats re-orthonormalising
///    a 3x3 basis that has drifted.
///  - They interpolate correctly (slerp): the shortest arc at constant angular
///    velocity, which matrices and Euler angles cannot do.
///
/// A *unit* quaternion represents a rotation of `angle` about a unit `axis` as
/// (axis * sin(angle/2), cos(angle/2)). The half-angle is why a quaternion and
/// its negation describe the same rotation — relevant in slerp below.
/// Matrices remain the form we *upload*: `toMat4` converts at the boundary.
struct quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f; // identity rotation

    constexpr quat() = default;
    constexpr quat(float x_, float y_, float z_, float w_)
        : x(x_), y(y_), z(z_), w(w_) {}

    static constexpr quat identity() { return quat{}; }
};

constexpr quat operator*(quat q, float s) {
    return {q.x * s, q.y * s, q.z * s, q.w * s};
}
constexpr quat operator+(quat a, quat b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w};
}
constexpr quat operator-(quat q) { return {-q.x, -q.y, -q.z, -q.w}; }

constexpr float dot(quat a, quat b) {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

/// Hamilton product: composes rotations. `a * b` applies **b first, then a** —
/// the same right-to-left reading as matrix composition.
constexpr quat operator*(quat a, quat b) {
    return quat{a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
                a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

inline float length(quat q) { return std::sqrt(dot(q, q)); }

/// Renormalise. Call periodically when accumulating rotations each frame, or
/// floating-point drift slowly turns the quaternion into a scale+rotation.
inline quat normalize(quat q) { return q * (1.0f / length(q)); }

/// For a unit quaternion this is the inverse rotation.
constexpr quat conjugate(quat q) { return {-q.x, -q.y, -q.z, q.w}; }

constexpr quat inverse(quat q) { return conjugate(q) * (1.0f / dot(q, q)); }

/// Build a rotation of `angleRadians` about `axis` (need not be unit length).
inline quat fromAxisAngle(vec3 axis, float angleRadians) {
    const vec3 a = normalize(axis);
    const float half = angleRadians * 0.5f;
    const float s = std::sin(half);
    return quat{a.x * s, a.y * s, a.z * s, std::cos(half)};
}

/// Rotate a vector by a unit quaternion.
inline vec3 rotate(quat q, vec3 v) {
    const vec3 u{q.x, q.y, q.z};
    // v' = v + 2 * cross(u, cross(u, v) + w*v)  — the expanded sandwich product
    // q*v*q^-1, avoiding building a matrix.
    return v + 2.0f * cross(u, cross(u, v) + v * q.w);
}

/// Convert to a rotation matrix — the form the GPU consumes. Assumes unit `q`.
inline mat4 toMat4(quat q) {
    const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;

    return mat4{
        vec4{1.0f - 2.0f * (yy + zz), 2.0f * (xy + wz), 2.0f * (xz - wy), 0.0f},
        vec4{2.0f * (xy - wz), 1.0f - 2.0f * (xx + zz), 2.0f * (yz + wx), 0.0f},
        vec4{2.0f * (xz + wy), 2.0f * (yz - wx), 1.0f - 2.0f * (xx + yy), 0.0f},
        vec4{0.0f, 0.0f, 0.0f, 1.0f}};
}

/// Spherical linear interpolation: constant angular velocity along the shortest
/// arc. This is the operation that justifies storing orientation as a quat.
inline quat slerp(quat a, quat b, float t) {
    float cosTheta = dot(a, b);

    // q and -q are the same rotation; flip to take the short way round.
    if (cosTheta < 0.0f) {
        b = -b;
        cosTheta = -cosTheta;
    }

    // Nearly parallel: sin(theta) -> 0 makes the general formula ill-
    // conditioned, so fall back to normalised linear interpolation.
    constexpr float kParallelThreshold = 0.9995f;
    if (cosTheta > kParallelThreshold) {
        return normalize(a + (b + (a * -1.0f)) * t);
    }

    const float theta = std::acos(cosTheta);
    const float sinTheta = std::sin(theta);
    const float wa = std::sin((1.0f - t) * theta) / sinTheta;
    const float wb = std::sin(t * theta) / sinTheta;
    return a * wa + b * wb;
}

} // namespace lumina::core
