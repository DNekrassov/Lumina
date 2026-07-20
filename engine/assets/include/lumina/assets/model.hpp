#pragma once

#include "lumina/core/handle.hpp"
#include "lumina/core/math/math.hpp"
#include "lumina/renderer/material.hpp"
#include "lumina/renderer/mesh.hpp"
#include "lumina/scene/transform.hpp"

#include <string>
#include <vector>

namespace lumina::assets {

/// Lifecycle of an asynchronously loaded asset.
///
/// A handle is returned to the caller *immediately*, before any data exists —
/// which is precisely why the engine names resources with generational handles
/// instead of pointers. A handle can refer to something that has not loaded
/// yet, and the assets layer can swap what sits behind it without any caller
/// updating a reference.
enum class AssetState {
    Pending, ///< queued or decoding on the load worker
    Ready,   ///< GPU resources created; safe to render
    Failed,  ///< file missing, parse error, or unsupported content
};

/// One drawable piece of a model: geometry plus the surface to shade it with.
/// A glTF file's mesh primitives map 1:1 onto these.
struct ModelPart {
    renderer::Mesh mesh;
    renderer::Material material;

    /// The accumulated transform of the node that draws this part.
    ///
    /// Vertices are stored in their authored LOCAL space (the hierarchy is
    /// preserved, not baked in), so a consumer with no scene graph must apply
    /// this to place the part correctly. Scene consumers ignore it and use the
    /// node tree below instead.
    core::mat4 worldTransform;
};

/// One node of the source file's hierarchy, preserved so a model can be
/// instantiated as a real, re-posable scene subtree.
struct ModelNode {
    std::string name;
    scene::Transform local;
    int parent = -1;              ///< index into Model::nodes, -1 = root
    std::vector<int> partIndices; ///< indices into Model::parts
};

/// A loaded model, ready to submit to the ForwardRenderer.
struct Model {
    std::vector<ModelPart> parts;
    std::vector<ModelNode> nodes;

    /// Axis-aligned bounds in model space, used to frame the camera on load.
    core::vec3 boundsMin{0.0f, 0.0f, 0.0f};
    core::vec3 boundsMax{0.0f, 0.0f, 0.0f};

    core::vec3 boundsCenter() const {
        return (boundsMin + boundsMax) * 0.5f;
    }
    /// Radius of a sphere enclosing the bounds — a convenient camera distance.
    float boundsRadius() const {
        return core::length(boundsMax - boundsMin) * 0.5f;
    }
};

/// Slot-map records. The handle aliases below are `Handle<TheseTypes>`, so the
/// manager's SlotMap handles ARE the public handles — no casting needed.
struct ModelAsset {
    AssetState state = AssetState::Pending;
    Model model;
    std::string path;
    /// Wall-clock milliseconds spent decoding on the worker (for the demo HUD).
    double decodeMs = 0.0;
};

struct TextureAsset {
    AssetState state = AssetState::Pending;
    rhi::TextureHandle texture;
    std::string path;
};

using ModelHandle = core::Handle<ModelAsset>;
using TextureHandle = core::Handle<TextureAsset>;

} // namespace lumina::assets
