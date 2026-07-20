#pragma once

#include "lumina/core/math/math.hpp"

namespace lumina::scene {

/// A node's local placement, stored as TRS rather than a matrix.
///
/// Keeping the components separate (instead of only a mat4) means position,
/// rotation and scale stay independently editable and interpolatable — you can
/// slerp the rotation without decomposing a matrix, which is exactly why
/// orientation is a quaternion (see core::quat).
///
/// The matrix is derived on demand: T * R * S, read right-to-left, so a vertex
/// is scaled first, then rotated, then translated. Any other order gives the
/// surprising results (scale applied along world axes after rotation, etc.).
struct Transform {
    core::vec3 position{0.0f, 0.0f, 0.0f};
    core::quat rotation = core::quat::identity();
    core::vec3 scale{1.0f, 1.0f, 1.0f};

    core::mat4 localMatrix() const {
        return core::translate(position) * core::toMat4(rotation) *
               core::scale(scale);
    }

    static Transform fromMatrix(const core::mat4& m);
};

} // namespace lumina::scene
