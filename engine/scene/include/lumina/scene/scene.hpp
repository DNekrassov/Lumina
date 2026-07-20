#pragma once

#include "lumina/core/math/math.hpp"
#include "lumina/core/slot_map.hpp"
#include "lumina/renderer/light.hpp"
#include "lumina/scene/node.hpp"

#include <string>
#include <vector>

namespace lumina::scene {

/// One item gathered by a traversal: what to draw and where.
struct DrawItem {
    renderer::Mesh mesh;
    renderer::Material material;
    core::mat4 transform;
};

/// A hierarchy of nodes with cached world transforms.
///
/// TRANSFORM CACHING is the point of this class. Recomputing every world matrix
/// every frame is wasteful when almost nothing moves; recomputing on every read
/// is worse, because a node deep in the tree would walk its whole ancestor chain
/// each time. Instead:
///
///   - changing a node's transform marks it AND its whole subtree dirty
///   - updateTransforms() then walks from the roots ONCE per frame, recomputing
///     only the dirty parts
///
/// So moving N nodes costs one pass, not N ancestor walks, and an unchanged
/// frame costs a cheap traversal with no matrix maths at all.
///
/// The scene deliberately does NOT own a renderer. `collect()` gathers draw
/// items and lights and hands them back; the caller submits them to a
/// ForwardRenderer. That keeps this layer above the renderer with no
/// back-dependency, and leaves culling and sorting as drop-ins at the same seam.
class Scene {
public:
    Scene();

    /// Create a node. Passing an invalid parent makes it a root.
    NodeHandle createNode(std::string name = {},
                          NodeHandle parent = NodeHandle::invalid());

    /// Destroy a node and its entire subtree, unlinking it from its parent.
    void destroyNode(NodeHandle handle);

    Node* node(NodeHandle handle) { return nodes_.get(handle); }
    const Node* node(NodeHandle handle) const { return nodes_.get(handle); }

    /// Re-attach a node under a different parent (invalid = make it a root).
    /// The node keeps its LOCAL transform, so it moves with the new parent.
    void setParent(NodeHandle handle, NodeHandle newParent);

    /// Replace a node's local transform and dirty its subtree.
    void setTransform(NodeHandle handle, const Transform& transform);

    /// Mutate a node's transform in place; dirties the subtree afterwards.
    /// Use when adjusting a single component (`t.position.x += ...`).
    template <typename Fn> void editTransform(NodeHandle handle, Fn&& edit) {
        if (Node* n = nodes_.get(handle)) {
            edit(n->local);
            markSubtreeDirty(handle);
        }
    }

    /// Recompute world matrices for every dirty subtree. Call once per frame,
    /// before collect().
    void updateTransforms();

    /// Gather visible meshes and enabled lights for rendering. Appends to the
    /// outputs rather than clearing them, so several scenes can feed one frame.
    void collect(std::vector<DrawItem>& drawItems,
                 renderer::LightSet& lights) const;

    const std::vector<NodeHandle>& roots() const { return roots_; }
    std::size_t nodeCount() const { return nodes_.size(); }

    /// World matrix of a node, or identity if the handle is stale. Only valid
    /// after updateTransforms().
    core::mat4 worldMatrix(NodeHandle handle) const;

private:
    void markSubtreeDirty(NodeHandle handle);
    void updateRecursive(NodeHandle handle, const core::mat4& parentWorld,
                         bool parentDirty);
    void collectRecursive(NodeHandle handle, std::vector<DrawItem>& drawItems,
                          renderer::LightSet& lights) const;
    void detachFromParent(NodeHandle handle);

    core::SlotMap<Node> nodes_;
    std::vector<NodeHandle> roots_;
};

} // namespace lumina::scene
