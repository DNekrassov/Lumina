#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/scene/scene.hpp"

#include <vector>

using namespace lumina;
using lumina::core::vec3;
using lumina::core::vec4;
using lumina::scene::NodeHandle;
using lumina::scene::Scene;
using lumina::scene::Transform;

namespace {

bool approx(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}
bool approx(vec3 a, vec3 b, float eps = 1e-4f) {
    return approx(a.x, b.x, eps) && approx(a.y, b.y, eps) &&
           approx(a.z, b.z, eps);
}

/// Where a node's origin ends up in world space.
vec3 worldPosition(const Scene& scene, NodeHandle handle) {
    return (scene.worldMatrix(handle) * vec4{0, 0, 0, 1}).xyz();
}

Transform at(vec3 position) {
    Transform t;
    t.position = position;
    return t;
}

} // namespace

TEST_CASE("a new node is a root unless given a parent") {
    Scene scene;
    const auto root = scene.createNode("root");
    const auto child = scene.createNode("child", root);

    CHECK(scene.nodeCount() == 2);
    CHECK(scene.roots().size() == 1);
    CHECK(scene.roots()[0] == root);

    REQUIRE(scene.node(root) != nullptr);
    CHECK(scene.node(root)->children.size() == 1);
    CHECK(scene.node(child)->parent == root);
}

TEST_CASE("world transform composes down three levels") {
    Scene scene;
    const auto a = scene.createNode("a");
    const auto b = scene.createNode("b", a);
    const auto c = scene.createNode("c", b);

    scene.setTransform(a, at({10, 0, 0}));
    scene.setTransform(b, at({0, 5, 0}));
    scene.setTransform(c, at({0, 0, 2}));
    scene.updateTransforms();

    // Each level adds its parent's offset.
    CHECK(approx(worldPosition(scene, a), vec3{10, 0, 0}));
    CHECK(approx(worldPosition(scene, b), vec3{10, 5, 0}));
    CHECK(approx(worldPosition(scene, c), vec3{10, 5, 2}));
}

TEST_CASE("moving a parent moves its whole subtree") {
    Scene scene;
    const auto parent = scene.createNode("parent");
    const auto child = scene.createNode("child", parent);
    const auto grandchild = scene.createNode("grandchild", child);

    scene.setTransform(child, at({1, 0, 0}));
    scene.setTransform(grandchild, at({1, 0, 0}));
    scene.updateTransforms();
    CHECK(approx(worldPosition(scene, grandchild), vec3{2, 0, 0}));

    // Only the parent changes; descendants keep their locals but must follow.
    scene.setTransform(parent, at({0, 10, 0}));
    scene.updateTransforms();
    CHECK(approx(worldPosition(scene, parent), vec3{0, 10, 0}));
    CHECK(approx(worldPosition(scene, child), vec3{1, 10, 0}));
    CHECK(approx(worldPosition(scene, grandchild), vec3{2, 10, 0}));
}

TEST_CASE("a parent's rotation orbits its children") {
    Scene scene;
    const auto pivot = scene.createNode("pivot");
    const auto satellite = scene.createNode("satellite", pivot);

    scene.setTransform(satellite, at({2, 0, 0}));

    // Rotate the pivot 90 degrees about Y: +X should swing to -Z.
    Transform spin;
    spin.rotation = core::fromAxisAngle({0, 1, 0}, core::radians(90.0f));
    scene.setTransform(pivot, spin);
    scene.updateTransforms();

    CHECK(approx(worldPosition(scene, satellite), vec3{0, 0, -2}));
}

TEST_CASE("a parent's scale scales its children's offsets") {
    Scene scene;
    const auto parent = scene.createNode("parent");
    const auto child = scene.createNode("child", parent);

    scene.setTransform(child, at({3, 0, 0}));
    Transform scaled;
    scaled.scale = {2, 2, 2};
    scene.setTransform(parent, scaled);
    scene.updateTransforms();

    CHECK(approx(worldPosition(scene, child), vec3{6, 0, 0}));
}

TEST_CASE("dirty flags clear after an update and stay clear when idle") {
    Scene scene;
    const auto root = scene.createNode("root");
    const auto child = scene.createNode("child", root);

    CHECK(scene.node(root)->dirty); // freshly created nodes need a first update
    scene.updateTransforms();
    CHECK_FALSE(scene.node(root)->dirty);
    CHECK_FALSE(scene.node(child)->dirty);

    // Touching the parent must re-dirty the descendant too, not just itself.
    scene.setTransform(root, at({1, 1, 1}));
    CHECK(scene.node(root)->dirty);
    CHECK(scene.node(child)->dirty);

    scene.updateTransforms();
    CHECK_FALSE(scene.node(child)->dirty);
}

TEST_CASE("reparenting keeps the local transform and adopts the new parent") {
    Scene scene;
    const auto a = scene.createNode("a");
    const auto b = scene.createNode("b");
    const auto child = scene.createNode("child", a);

    scene.setTransform(a, at({10, 0, 0}));
    scene.setTransform(b, at({0, 0, 100}));
    scene.setTransform(child, at({1, 0, 0}));
    scene.updateTransforms();
    CHECK(approx(worldPosition(scene, child), vec3{11, 0, 0}));

    scene.setParent(child, b);
    scene.updateTransforms();

    // Local offset is unchanged, so it now sits relative to b.
    CHECK(approx(worldPosition(scene, child), vec3{1, 0, 100}));
    CHECK(scene.node(a)->children.empty());
    CHECK(scene.node(b)->children.size() == 1);
}

TEST_CASE("reparenting a node under its own descendant is refused") {
    Scene scene;
    const auto parent = scene.createNode("parent");
    const auto child = scene.createNode("child", parent);

    // Would create a cycle and hang any traversal.
    scene.setParent(parent, child);

    CHECK(scene.node(parent)->parent == NodeHandle::invalid());
    CHECK(scene.node(child)->parent == parent);
    scene.updateTransforms(); // must terminate
}

TEST_CASE("destroying a node removes its subtree and invalidates handles") {
    Scene scene;
    const auto root = scene.createNode("root");
    const auto child = scene.createNode("child", root);
    const auto grandchild = scene.createNode("grandchild", child);
    CHECK(scene.nodeCount() == 3);

    scene.destroyNode(child);

    CHECK(scene.nodeCount() == 1);
    // Stale handles resolve to nullptr rather than to a recycled slot — the
    // reason nodes are named by generational handles.
    CHECK(scene.node(child) == nullptr);
    CHECK(scene.node(grandchild) == nullptr);
    CHECK(scene.node(root)->children.empty());
}

TEST_CASE("destroying a root removes it from the root list") {
    Scene scene;
    const auto a = scene.createNode("a");
    const auto b = scene.createNode("b");
    CHECK(scene.roots().size() == 2);

    scene.destroyNode(a);
    CHECK(scene.roots().size() == 1);
    CHECK(scene.roots()[0] == b);
}

TEST_CASE("collect gathers visible meshes with their world transforms") {
    Scene scene;
    const auto parent = scene.createNode("parent");
    const auto child = scene.createNode("child", parent);

    scene.node(child)->mesh = scene::MeshAttachment{};
    scene.setTransform(parent, at({5, 0, 0}));
    scene.setTransform(child, at({1, 0, 0}));
    scene.updateTransforms();

    std::vector<scene::DrawItem> items;
    renderer::LightSet lights;
    scene.collect(items, lights);

    REQUIRE(items.size() == 1);
    CHECK(approx((items[0].transform * vec4{0, 0, 0, 1}).xyz(), vec3{6, 0, 0}));
}

TEST_CASE("collect skips hidden meshes and disabled lights") {
    Scene scene;
    const auto hidden = scene.createNode("hidden");
    scene.node(hidden)->mesh = scene::MeshAttachment{};
    scene.node(hidden)->mesh->visible = false;

    const auto off = scene.createNode("off");
    scene.node(off)->light = scene::LightAttachment{};
    scene.node(off)->light->enabled = false;

    scene.updateTransforms();
    std::vector<scene::DrawItem> items;
    renderer::LightSet lights;
    scene.collect(items, lights);

    CHECK(items.empty());
    CHECK(lights.pointLights.empty());
}

TEST_CASE("a light attachment takes its position from the node's world matrix") {
    Scene scene;
    const auto rig = scene.createNode("rig");
    const auto lamp = scene.createNode("lamp", rig);
    scene.node(lamp)->light = scene::LightAttachment{};

    scene.setTransform(rig, at({0, 4, 0}));
    scene.setTransform(lamp, at({3, 0, 0}));
    scene.updateTransforms();

    std::vector<scene::DrawItem> items;
    renderer::LightSet lights;
    scene.collect(items, lights);

    REQUIRE(lights.pointLights.size() == 1);
    // Lights follow whatever they are parented to.
    CHECK(approx(lights.pointLights[0].position, vec3{3, 4, 0}));
}

TEST_CASE("collect never exceeds the shader's point-light capacity") {
    Scene scene;
    for (std::size_t i = 0; i < renderer::LightSet::kMaxPointLights + 3; ++i) {
        const auto n = scene.createNode("lamp");
        scene.node(n)->light = scene::LightAttachment{};
    }
    scene.updateTransforms();

    std::vector<scene::DrawItem> items;
    renderer::LightSet lights;
    scene.collect(items, lights);

    CHECK(lights.pointLights.size() == renderer::LightSet::kMaxPointLights);
}

TEST_CASE("Transform::fromMatrix round-trips a TRS composition") {
    Transform original;
    original.position = {1.0f, -2.0f, 3.0f};
    original.rotation = core::fromAxisAngle(core::normalize(vec3{1, 2, 3}),
                                            core::radians(50.0f));
    original.scale = {2.0f, 2.0f, 2.0f};

    const Transform decomposed = Transform::fromMatrix(original.localMatrix());

    CHECK(approx(decomposed.position, original.position));
    CHECK(approx(decomposed.scale, original.scale));
    // A quaternion and its negation are the same rotation, so compare the
    // matrices rather than the components.
    const auto a = core::toMat4(decomposed.rotation);
    const auto b = core::toMat4(original.rotation);
    for (int c = 0; c < 4; ++c) {
        CHECK(approx(a[c].xyz(), b[c].xyz(), 1e-3f));
    }
}
