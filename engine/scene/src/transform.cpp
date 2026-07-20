#include "lumina/scene/transform.hpp"

#include <cmath>

namespace lumina::scene {

Transform Transform::fromMatrix(const core::mat4& m) {
    Transform out;

    // Translation is simply the last column under column-major storage.
    out.position = m[3].xyz();

    // Scale is the length of each basis vector.
    const core::vec3 axisX = m[0].xyz();
    const core::vec3 axisY = m[1].xyz();
    const core::vec3 axisZ = m[2].xyz();
    out.scale = {core::length(axisX), core::length(axisY), core::length(axisZ)};

    // Strip the scale off to leave a pure rotation basis, guarding against a
    // degenerate (zero-scale) axis.
    const auto safeDiv = [](core::vec3 v, float s) {
        return s > 1e-8f ? v / s : core::vec3{0.0f, 0.0f, 0.0f};
    };
    const core::vec3 r0 = safeDiv(axisX, out.scale.x);
    const core::vec3 r1 = safeDiv(axisY, out.scale.y);
    const core::vec3 r2 = safeDiv(axisZ, out.scale.z);

    // Rotation matrix -> quaternion (Shepperd's method): pick the branch with
    // the largest denominator so the division stays well-conditioned.
    const float trace = r0.x + r1.y + r2.z;
    core::quat q;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q.w = 0.25f * s;
        q.x = (r1.z - r2.y) / s;
        q.y = (r2.x - r0.z) / s;
        q.z = (r0.y - r1.x) / s;
    } else if (r0.x > r1.y && r0.x > r2.z) {
        const float s = std::sqrt(1.0f + r0.x - r1.y - r2.z) * 2.0f;
        q.w = (r1.z - r2.y) / s;
        q.x = 0.25f * s;
        q.y = (r1.x + r0.y) / s;
        q.z = (r2.x + r0.z) / s;
    } else if (r1.y > r2.z) {
        const float s = std::sqrt(1.0f + r1.y - r0.x - r2.z) * 2.0f;
        q.w = (r2.x - r0.z) / s;
        q.x = (r1.x + r0.y) / s;
        q.y = 0.25f * s;
        q.z = (r2.y + r1.z) / s;
    } else {
        const float s = std::sqrt(1.0f + r2.z - r0.x - r1.y) * 2.0f;
        q.w = (r0.y - r1.x) / s;
        q.x = (r2.x + r0.z) / s;
        q.y = (r2.y + r1.z) / s;
        q.z = 0.25f * s;
    }
    out.rotation = core::normalize(q);
    return out;
}

} // namespace lumina::scene
