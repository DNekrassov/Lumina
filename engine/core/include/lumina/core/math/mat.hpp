#pragma once

#include "lumina/core/math/vec.hpp"

namespace lumina::core {

/// A 4x4 matrix stored as **four columns** (column-major), matching OpenGL and
/// glm. Two consequences worth internalising:
///
///  - `m[i]` is COLUMN i (a vec4), not a row. Element (row r, col c) is m[c][r].
///  - Column-major storage means `data()` can be handed straight to GL/UBOs with
///    no transpose.
///
/// Convention is column-vector: a point is transformed as `v' = M * v`, so
/// composition reads right-to-left — `MVP = projection * view * model` applies
/// model first.
struct mat4 {
    vec4 cols[4];

    /// Default-constructs the IDENTITY matrix (not zero) — the overwhelmingly
    /// common starting point for transform composition.
    constexpr mat4()
        : cols{vec4{1, 0, 0, 0}, vec4{0, 1, 0, 0}, vec4{0, 0, 1, 0},
               vec4{0, 0, 0, 1}} {}

    /// Diagonal matrix: mat4(1) is identity, mirroring glm::mat4(1.0f).
    constexpr explicit mat4(float d)
        : cols{vec4{d, 0, 0, 0}, vec4{0, d, 0, 0}, vec4{0, 0, d, 0},
               vec4{0, 0, 0, d}} {}

    constexpr mat4(vec4 c0, vec4 c1, vec4 c2, vec4 c3) : cols{c0, c1, c2, c3} {}

    constexpr vec4& operator[](int c) { return cols[c]; }
    constexpr const vec4& operator[](int c) const { return cols[c]; }

    /// Raw pointer to 16 contiguous floats, column-major — GL/UBO upload ready.
    const float* data() const { return &cols[0].x; }

    static constexpr mat4 identity() { return mat4{}; }
};

// The GL-upload contract depends on this being a tight 16-float block.
static_assert(sizeof(mat4) == 16 * sizeof(float),
              "mat4 must be tightly packed for direct GPU upload");

/// Matrix * column-vector. Expands to a linear combination of the columns —
/// which is exactly why column-major storage is natural for this convention.
constexpr vec4 operator*(const mat4& m, const vec4& v) {
    return m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3] * v.w;
}

/// Matrix product. Each column of the result is `a` applied to the
/// corresponding column of `b`.
constexpr mat4 operator*(const mat4& a, const mat4& b) {
    return mat4{a * b[0], a * b[1], a * b[2], a * b[3]};
}

constexpr bool operator==(const mat4& a, const mat4& b) {
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3];
}

constexpr mat4 transpose(const mat4& m) {
    return mat4{vec4{m[0].x, m[1].x, m[2].x, m[3].x},
                vec4{m[0].y, m[1].y, m[2].y, m[3].y},
                vec4{m[0].z, m[1].z, m[2].z, m[3].z},
                vec4{m[0].w, m[1].w, m[2].w, m[3].w}};
}

/// Inverse of an affine transform (upper-left 3x3 + translation, bottom row
/// 0,0,0,1). Much cheaper than a general 4x4 inverse and covers every transform
/// the engine builds. Handles rotation, scale and shear — not projection.
inline mat4 inverseAffine(const mat4& m) {
    const vec3 c0 = m[0].xyz();
    const vec3 c1 = m[1].xyz();
    const vec3 c2 = m[2].xyz();

    // Rows of the adjugate; dot(c0, r0) is the determinant.
    const vec3 r0 = cross(c1, c2);
    const vec3 r1 = cross(c2, c0);
    const vec3 r2 = cross(c0, c1);
    const float invDet = 1.0f / dot(c0, r0);

    const vec3 i0 = r0 * invDet; // these are the ROWS of the inverted 3x3
    const vec3 i1 = r1 * invDet;
    const vec3 i2 = r2 * invDet;

    const vec3 t = m[3].xyz();
    // Translation of the inverse is -(inv3 * t).
    const vec3 invT{-dot(i0, t), -dot(i1, t), -dot(i2, t)};

    // Store the inverted 3x3 rows back as columns.
    return mat4{vec4{i0.x, i1.x, i2.x, 0.0f}, vec4{i0.y, i1.y, i2.y, 0.0f},
                vec4{i0.z, i1.z, i2.z, 0.0f}, vec4{invT, 1.0f}};
}

/// General 4x4 inverse (cofactor expansion). Unlike inverseAffine, this handles
/// a PROJECTION matrix too — which is what unprojecting a screen pixel into a
/// world-space ray needs (inverse(projection * view)). Returns identity for a
/// singular matrix. Operates on the tight column-major float block so it lines
/// up with data() and the GL convention.
inline mat4 inverse(const mat4& mat) {
    const float* m = mat.data();
    float inv[16];

    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] -
             m[9] * m[6] * m[15] + m[9] * m[7] * m[14] +
             m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] +
             m[8] * m[6] * m[15] - m[8] * m[7] * m[14] -
             m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] -
             m[8] * m[5] * m[15] + m[8] * m[7] * m[13] +
             m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] +
              m[8] * m[5] * m[14] - m[8] * m[6] * m[13] -
              m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] +
             m[9] * m[2] * m[15] - m[9] * m[3] * m[14] -
             m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] -
             m[8] * m[2] * m[15] + m[8] * m[3] * m[14] +
             m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] +
             m[8] * m[1] * m[15] - m[8] * m[3] * m[13] -
             m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] -
              m[8] * m[1] * m[14] + m[8] * m[2] * m[13] +
              m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] -
             m[5] * m[2] * m[15] + m[5] * m[3] * m[14] +
             m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] +
             m[4] * m[2] * m[15] - m[4] * m[3] * m[14] -
             m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] -
              m[4] * m[1] * m[15] + m[4] * m[3] * m[13] +
              m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] +
              m[4] * m[1] * m[14] - m[4] * m[2] * m[13] -
              m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] +
             m[5] * m[2] * m[11] - m[5] * m[3] * m[10] -
             m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] -
             m[4] * m[2] * m[11] + m[4] * m[3] * m[10] +
             m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] +
              m[4] * m[1] * m[11] - m[4] * m[3] * m[9] -
              m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] -
              m[4] * m[1] * m[10] + m[4] * m[2] * m[9] +
              m[8] * m[1] * m[6] - m[8] * m[2] * m[5];

    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (det == 0.0f) {
        return mat4::identity();
    }
    det = 1.0f / det;

    return mat4{vec4{inv[0] * det, inv[1] * det, inv[2] * det, inv[3] * det},
                vec4{inv[4] * det, inv[5] * det, inv[6] * det, inv[7] * det},
                vec4{inv[8] * det, inv[9] * det, inv[10] * det, inv[11] * det},
                vec4{inv[12] * det, inv[13] * det, inv[14] * det, inv[15] * det}};
}

} // namespace lumina::core
