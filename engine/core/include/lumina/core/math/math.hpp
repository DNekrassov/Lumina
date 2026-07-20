#pragma once

// Umbrella header for the hand-rolled math library. Include this rather than
// the individual pieces unless you specifically want to keep a header light.
//
// Conventions (chosen to match glm/OpenGL so glm stays a drop-in fallback):
//   - Column-major matrix storage; `m[i]` is column i. Element (row r, col c)
//     is m[c][r]. Uploads to GL/UBOs with no transpose.
//   - Column-vector convention: v' = M * v, so composition reads right-to-left
//     (MVP = projection * view * model applies model first).
//   - Right-handed coordinates; the camera looks down its own -Z.
//   - Angles are RADIANS everywhere; use radians()/degrees() to convert.

#include "lumina/core/math/mat.hpp"
#include "lumina/core/math/quat.hpp"
#include "lumina/core/math/transform.hpp"
#include "lumina/core/math/vec.hpp"

namespace lumina {

/// Convenience alias: the math types live in lumina::core but read better as
/// lumina::math at call sites (`math::vec3`, `math::perspective(...)`).
namespace math = core;

} // namespace lumina
