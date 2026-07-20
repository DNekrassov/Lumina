#include "lumina/scene/scene.hpp"

#include <algorithm>
#include <utility>

namespace lumina::scene {

Scene::Scene() = default;

NodeHandle Scene::createNode(std::string name, NodeHandle parent) {
    Node node;
    node.name = std::move(name);
    node.parent = parent;
    node.dirty = true;

    const NodeHandle handle = nodes_.insert(std::move(node));

    if (Node* parentNode = nodes_.get(parent)) {
        parentNode->children.push_back(handle);
    } else {
        // Invalid or stale parent => it is a root.
        if (Node* self = nodes_.get(handle)) {
            self->parent = NodeHandle::invalid();
        }
        roots_.push_back(handle);
    }
    return handle;
}

void Scene::detachFromParent(NodeHandle handle) {
    const Node* self = nodes_.get(handle);
    if (self == nullptr) {
        return;
    }

    if (Node* parentNode = nodes_.get(self->parent)) {
        auto& siblings = parentNode->children;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), handle),
                       siblings.end());
    } else {
        roots_.erase(std::remove(roots_.begin(), roots_.end(), handle),
                     roots_.end());
    }
}

void Scene::destroyNode(NodeHandle handle) {
    Node* self = nodes_.get(handle);
    if (self == nullptr) {
        return;
    }

    // Copy the child list: erasing recursively mutates the original.
    const std::vector<NodeHandle> children = self->children;
    for (NodeHandle child : children) {
        destroyNode(child);
    }

    detachFromParent(handle);
    // Erasing bumps the slot's generation, so any handle still naming this node
    // now resolves to nullptr rather than to whatever reuses the slot.
    nodes_.erase(handle);
}

void Scene::setParent(NodeHandle handle, NodeHandle newParent) {
    Node* self = nodes_.get(handle);
    if (self == nullptr || handle == newParent) {
        return;
    }

    // Reparenting a node under its own descendant would create a cycle and an
    // infinite traversal, so walk up from the target and refuse if we meet it.
    for (NodeHandle walk = newParent; walk.isValid();) {
        if (walk == handle) {
            return;
        }
        const Node* n = nodes_.get(walk);
        walk = n ? n->parent : NodeHandle::invalid();
    }

    detachFromParent(handle);

    if (Node* parentNode = nodes_.get(newParent)) {
        self->parent = newParent;
        parentNode->children.push_back(handle);
    } else {
        self->parent = NodeHandle::invalid();
        roots_.push_back(handle);
    }
    markSubtreeDirty(handle);
}

void Scene::setTransform(NodeHandle handle, const Transform& transform) {
    if (Node* self = nodes_.get(handle)) {
        self->local = transform;
        markSubtreeDirty(handle);
    }
}

void Scene::markSubtreeDirty(NodeHandle handle) {
    Node* self = nodes_.get(handle);
    if (self == nullptr) {
        return;
    }
    // Invariant: a dirty node always has a fully dirty subtree, because this
    // function marks the whole subtree and updateTransforms() clears it top-down
    // as one pass. So finding a node already dirty means there is nothing left
    // to walk — which keeps repeated edits in one frame cheap.
    if (self->dirty) {
        return;
    }
    self->dirty = true;
    for (NodeHandle child : self->children) {
        markSubtreeDirty(child);
    }
}

void Scene::updateTransforms() {
    const core::mat4 identity;
    for (NodeHandle root : roots_) {
        updateRecursive(root, identity, false);
    }
}

void Scene::updateRecursive(NodeHandle handle, const core::mat4& parentWorld,
                            bool parentDirty) {
    Node* self = nodes_.get(handle);
    if (self == nullptr) {
        return;
    }

    // Recompute if this node changed, or if an ancestor did — a parent moving
    // invalidates every descendant's world matrix even though their locals are
    // untouched.
    const bool needsUpdate = self->dirty || parentDirty;
    if (needsUpdate) {
        self->world = parentWorld * self->local.localMatrix();
        self->dirty = false;
    }

    for (NodeHandle child : self->children) {
        updateRecursive(child, self->world, needsUpdate);
    }
}

core::mat4 Scene::worldMatrix(NodeHandle handle) const {
    const Node* self = nodes_.get(handle);
    return self ? self->world : core::mat4::identity();
}

void Scene::collect(std::vector<DrawItem>& drawItems,
                    renderer::LightSet& lights) const {
    for (NodeHandle root : roots_) {
        collectRecursive(root, drawItems, lights);
    }
}

void Scene::collectRecursive(NodeHandle handle, std::vector<DrawItem>& drawItems,
                             renderer::LightSet& lights) const {
    const Node* self = nodes_.get(handle);
    if (self == nullptr) {
        return;
    }

    if (self->mesh.has_value() && self->mesh->visible) {
        drawItems.push_back(
            DrawItem{self->mesh->mesh, self->mesh->material, self->world});
    }

    if (self->light.has_value() && self->light->enabled &&
        lights.pointLights.size() < renderer::LightSet::kMaxPointLights) {
        renderer::PointLight point;
        // A light's position comes from its node, so it follows whatever it is
        // parented to — the whole reason to attach lights to the graph.
        point.position = self->world[3].xyz();
        point.color = self->light->color;
        point.intensity = self->light->intensity;
        point.range = self->light->range;
        point.enabled = true;
        lights.pointLights.push_back(point);
    }

    for (NodeHandle child : self->children) {
        collectRecursive(child, drawItems, lights);
    }
}

} // namespace lumina::scene
