#include "lumina/editor/picking.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace lumina::editor {

Ray rayFromViewportUv(core::vec2 uv, const core::mat4& invViewProj,
                      core::vec3 eye) {
    // uv (top-left origin, y down) -> NDC (y up): x in [-1,1], y in [1,-1].
    const float ndcX = uv.x * 2.0f - 1.0f;
    const float ndcY = 1.0f - uv.y * 2.0f;

    // Unproject a point on the far plane (z = +1 in GL clip space) and shoot the
    // ray from the eye through it. The perspective divide by w is what makes this
    // need a GENERAL inverse, not the affine one.
    const core::vec4 farClip{ndcX, ndcY, 1.0f, 1.0f};
    const core::vec4 farWorld = invViewProj * farClip;
    const core::vec3 farPoint = farWorld.xyz() * (1.0f / farWorld.w);

    Ray ray;
    ray.origin = eye;
    ray.direction = core::normalize(farPoint - eye);
    return ray;
}

float raySphereHit(const Ray& ray, core::vec3 center, float radius) {
    // Solve |origin + t*dir - center|^2 = radius^2 for the smallest t >= 0.
    // dir is unit length, so the quadratic's a-term is 1.
    const core::vec3 oc = ray.origin - center;
    const float b = core::dot(oc, ray.direction);
    const float c = core::dot(oc, oc) - radius * radius;
    const float disc = b * b - c;
    if (disc < 0.0f) {
        return -1.0f; // no intersection
    }
    const float sqrtD = std::sqrt(disc);
    const float t0 = -b - sqrtD;
    if (t0 >= 0.0f) {
        return t0; // entering the sphere ahead of the origin
    }
    const float t1 = -b + sqrtD;
    return t1 >= 0.0f ? t1 : -1.0f; // origin inside the sphere, else behind
}

namespace {

/// Largest world-space scale along any axis of an affine matrix — grows a
/// local-space bounding-sphere radius into world space conservatively.
float maxAxisScale(const core::mat4& m) {
    const float sx = core::length(m[0].xyz());
    const float sy = core::length(m[1].xyz());
    const float sz = core::length(m[2].xyz());
    return std::max(sx, std::max(sy, sz));
}

void pickRecursive(const scene::Scene& scene, scene::NodeHandle handle,
                   const Ray& ray, float& bestT, scene::NodeHandle& best) {
    const scene::Node* n = scene.node(handle);
    if (n == nullptr) {
        return;
    }
    if (n->mesh.has_value()) {
        const renderer::Mesh& mesh = n->mesh->mesh;
        const core::mat4 world = scene.worldMatrix(handle);
        const core::vec3 center =
            (world * core::vec4{mesh.boundsCenter(), 1.0f}).xyz();
        const float radius = mesh.boundsRadius() * maxAxisScale(world);
        if (radius > 0.0f) {
            const float t = raySphereHit(ray, center, radius);
            if (t >= 0.0f && t < bestT) {
                bestT = t;
                best = handle;
            }
        }
    }
    for (scene::NodeHandle child : n->children) {
        pickRecursive(scene, child, ray, bestT, best);
    }
}

} // namespace

scene::NodeHandle pickNode(const scene::Scene& scene,
                           const renderer::Camera& camera, core::vec2 uv) {
    const core::mat4 invViewProj = core::inverse(camera.viewProjection());
    const Ray ray = rayFromViewportUv(uv, invViewProj, camera.position());

    float bestT = std::numeric_limits<float>::max();
    scene::NodeHandle best = scene::NodeHandle::invalid();
    for (scene::NodeHandle root : scene.roots()) {
        pickRecursive(scene, root, ray, bestT, best);
    }
    return best;
}

} // namespace lumina::editor
