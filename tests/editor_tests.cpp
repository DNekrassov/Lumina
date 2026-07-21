#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/editor/picking.hpp"
#include "lumina/renderer/camera.hpp"
#include "lumina/scene/scene.hpp"

using namespace lumina;
using core::vec2;
using core::vec3;

namespace {

/// A mesh with a set local AABB but no real GPU buffers — picking only reads the
/// bounds, so this is all a pure ray-vs-bounds test needs (no device, no window).
renderer::Mesh boundedMesh(vec3 halfExtents = vec3{0.5f, 0.5f, 0.5f}) {
    renderer::Mesh m;
    m.boundsMin = vec3{-halfExtents.x, -halfExtents.y, -halfExtents.z};
    m.boundsMax = halfExtents;
    return m;
}

/// A node carrying `mesh` at world position `pos`.
scene::NodeHandle addMeshNode(scene::Scene& scene, vec3 pos,
                              const renderer::Mesh& mesh) {
    const scene::NodeHandle h = scene.createNode("m");
    scene::Transform t;
    t.position = pos;
    scene.setTransform(h, t);
    scene::MeshAttachment att;
    att.mesh = mesh;
    scene.node(h)->mesh = att;
    return h;
}

/// A camera at `eye` looking at the origin, square aspect, 60-degree vertical FOV.
renderer::Camera cameraLookingAtOrigin(vec3 eye) {
    renderer::Camera cam;
    cam.setPerspective(core::radians(60.0f), 1.0f, 0.1f, 100.0f);
    cam.lookAt(eye, vec3{0.0f, 0.0f, 0.0f});
    return cam;
}

} // namespace

// -------------------------------------------------------------- ray casting --

TEST_CASE("the centre pixel unprojects to a ray pointing into the scene") {
    // Camera at +Z looking at the origin: the centre ray must travel toward -Z.
    renderer::Camera cam = cameraLookingAtOrigin(vec3{0.0f, 0.0f, 5.0f});
    const core::mat4 invVp = core::inverse(cam.viewProjection());

    const editor::Ray ray =
        editor::rayFromViewportUv(vec2{0.5f, 0.5f}, invVp, cam.position());

    CHECK(ray.origin.z == doctest::Approx(5.0f));
    CHECK(ray.direction.x == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK(ray.direction.y == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK(ray.direction.z == doctest::Approx(-1.0f).epsilon(1e-4));
}

TEST_CASE("top and bottom pixels unproject above and below the centre") {
    renderer::Camera cam = cameraLookingAtOrigin(vec3{0.0f, 0.0f, 5.0f});
    const core::mat4 invVp = core::inverse(cam.viewProjection());

    // uv y=0 is the TOP of the viewport; with a camera looking down -Z that ray
    // tilts toward +Y (up). y=1 is the bottom, tilting toward -Y.
    const editor::Ray top =
        editor::rayFromViewportUv(vec2{0.5f, 0.0f}, invVp, cam.position());
    const editor::Ray bottom =
        editor::rayFromViewportUv(vec2{0.5f, 1.0f}, invVp, cam.position());

    CHECK(top.direction.y > 0.0f);
    CHECK(bottom.direction.y < 0.0f);
}

// ------------------------------------------------------------ ray vs sphere --

TEST_CASE("ray vs sphere returns the near hit, misses, and inside cases") {
    const editor::Ray ray{vec3{0.0f, 0.0f, 5.0f}, vec3{0.0f, 0.0f, -1.0f}};

    // Head-on: enters a unit sphere at the origin at t = 5 - 1 = 4.
    CHECK(editor::raySphereHit(ray, vec3{0.0f, 0.0f, 0.0f}, 1.0f) ==
          doctest::Approx(4.0f));

    // Off to the side of the ray: no intersection.
    CHECK(editor::raySphereHit(ray, vec3{5.0f, 0.0f, 0.0f}, 1.0f) < 0.0f);

    // Behind the origin (ray travels toward -Z, sphere is at +Z): no hit.
    CHECK(editor::raySphereHit(ray, vec3{0.0f, 0.0f, 9.0f}, 1.0f) < 0.0f);

    // Origin inside the sphere: still a valid (exit) hit at t >= 0.
    const editor::Ray inside{vec3{0.0f, 0.0f, 0.0f}, vec3{0.0f, 0.0f, -1.0f}};
    CHECK(editor::raySphereHit(inside, vec3{0.0f, 0.0f, 0.0f}, 2.0f) >= 0.0f);
}

// -------------------------------------------------------------- pick a node --

TEST_CASE("clicking the centre selects the object under it; empty space misses") {
    scene::Scene scene;
    const scene::NodeHandle node =
        addMeshNode(scene, vec3{0.0f, 0.0f, 0.0f}, boundedMesh());
    scene.updateTransforms();

    renderer::Camera cam = cameraLookingAtOrigin(vec3{0.0f, 0.0f, 5.0f});

    CHECK(editor::pickNode(scene, cam, vec2{0.5f, 0.5f}) == node);
    // A corner ray flies past the small centred box.
    CHECK_FALSE(editor::pickNode(scene, cam, vec2{0.02f, 0.02f}).isValid());
}

TEST_CASE("picking returns the nearest of two objects along the ray") {
    scene::Scene scene;
    // Both on the view axis; `near` is closer to the camera at +Z.
    const scene::NodeHandle nearNode =
        addMeshNode(scene, vec3{0.0f, 0.0f, 2.0f}, boundedMesh());
    const scene::NodeHandle farNode =
        addMeshNode(scene, vec3{0.0f, 0.0f, -2.0f}, boundedMesh());
    scene.updateTransforms();

    renderer::Camera cam = cameraLookingAtOrigin(vec3{0.0f, 0.0f, 6.0f});

    const scene::NodeHandle hit = editor::pickNode(scene, cam, vec2{0.5f, 0.5f});
    CHECK(hit == nearNode);
    CHECK(hit != farNode);
}

TEST_CASE("world scale grows the pick sphere so a scaled node stays clickable") {
    scene::Scene scene;
    // A unit box scaled up 4x should be hit by a ray that would miss it at 1x.
    const scene::NodeHandle node =
        addMeshNode(scene, vec3{0.0f, 0.0f, 0.0f}, boundedMesh());
    scene::Transform t;
    t.scale = vec3{4.0f, 4.0f, 4.0f};
    scene.setTransform(node, t);
    scene.updateTransforms();

    renderer::Camera cam = cameraLookingAtOrigin(vec3{0.0f, 0.0f, 5.0f});
    // An off-centre click that clears the unit box but lands within the 4x one.
    CHECK(editor::pickNode(scene, cam, vec2{0.62f, 0.5f}) == node);
}

TEST_CASE("nodes without a mesh are not pickable") {
    scene::Scene scene;
    const scene::NodeHandle anchor = scene.createNode("anchor"); // no mesh
    scene.updateTransforms();
    (void)anchor;

    renderer::Camera cam = cameraLookingAtOrigin(vec3{0.0f, 0.0f, 5.0f});
    CHECK_FALSE(editor::pickNode(scene, cam, vec2{0.5f, 0.5f}).isValid());
}
