#pragma once

#include "lumina/core/handle.hpp"
#include "lumina/core/math/math.hpp"
#include "lumina/renderer/material.hpp"
#include "lumina/renderer/mesh.hpp"
#include "lumina/scene/transform.hpp"

#include <optional>
#include <string>
#include <vector>

namespace lumina::scene {

struct Node;

/// Nodes are named by generational handles, like every other engine resource.
///
/// For a tree this buys more than consistency: reparenting and deletion never
/// leave a dangling pointer, and a handle to a destroyed node resolves to
/// nullptr instead of silently referring to whatever reused its slot.
using NodeHandle = core::Handle<Node>;

/// Geometry attached to a node.
struct MeshAttachment {
    renderer::Mesh mesh;
    renderer::Material material;
    bool visible = true;
};

/// A point light attached to a node. Its position comes from the node's world
/// transform, so lights move with whatever they are parented to.
struct LightAttachment {
    core::vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
    float range = 10.0f;
    bool enabled = true;
};

/// One node of the scene graph.
///
/// Deliberately ONE concrete type with optional attachments rather than a
/// MeshNode/LightNode/CameraNode class hierarchy. Subclasses would need
/// polymorphic storage (defeating the slot-map) and virtual dispatch in the
/// traversal, for no expressive gain — a node can carry a mesh AND a light this
/// way, which an inheritance tree makes awkward. It is a step toward the ECS the
/// architecture lists as a later alternative, without committing to one.
struct Node {
    std::string name;

    /// Placement relative to the parent.
    Transform local;

    /// Cached parent-composed transform, valid when `dirty` is false.
    core::mat4 world;

    /// Set when this node's local transform changed (or an ancestor's did), so
    /// the next updateTransforms() knows to recompute this subtree.
    bool dirty = true;

    NodeHandle parent;
    std::vector<NodeHandle> children;

    std::optional<MeshAttachment> mesh;
    std::optional<LightAttachment> light;
};

} // namespace lumina::scene
