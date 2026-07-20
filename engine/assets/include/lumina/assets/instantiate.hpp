#pragma once

#include "lumina/assets/model.hpp"
#include "lumina/scene/scene.hpp"

namespace lumina::assets {

/// Build a loaded model's node hierarchy into a scene, returning the root node
/// created for it.
///
/// This lives in assets rather than scene because of layering: assets (L5) sits
/// above scene (L4), so it may depend on it — the reverse is not allowed, and
/// the scene must stay ignorant of file formats.
///
/// The result is a real, re-posable subtree: for CesiumMilkTruck the wheels
/// become child nodes of the body, so moving the body moves the wheels. That is
/// what the M3b transform-baking compromise prevented.
///
/// A single wrapper node is always created so the whole model can be positioned
/// with one transform even when the file has several roots.
scene::NodeHandle instantiateModel(
    const Model& model, scene::Scene& scene,
    scene::NodeHandle parent = scene::NodeHandle::invalid(),
    const std::string& name = "model");

} // namespace lumina::assets
