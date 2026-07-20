#include "lumina/assets/instantiate.hpp"

#include <vector>

namespace lumina::assets {

scene::NodeHandle instantiateModel(const Model& model, scene::Scene& scene,
                                   scene::NodeHandle parent,
                                   const std::string& name) {
    const scene::NodeHandle root = scene.createNode(name, parent);

    // Map model-node index -> created scene node, so children can find their
    // parent regardless of the order nodes appear in the file.
    std::vector<scene::NodeHandle> created(model.nodes.size(),
                                           scene::NodeHandle::invalid());

    // glTF permits a child to be listed before its parent, so resolve
    // iteratively: each pass creates every node whose parent already exists,
    // repeating until nothing new can be created.
    bool progressed = true;
    while (progressed) {
        progressed = false;
        for (std::size_t i = 0; i < model.nodes.size(); ++i) {
            if (created[i].isValid()) {
                continue;
            }
            const ModelNode& modelNode = model.nodes[i];

            scene::NodeHandle parentHandle = root;
            if (modelNode.parent >= 0) {
                const auto parentIndex =
                    static_cast<std::size_t>(modelNode.parent);
                if (parentIndex >= created.size() ||
                    !created[parentIndex].isValid()) {
                    continue; // parent not built yet; catch it next pass
                }
                parentHandle = created[parentIndex];
            }

            const scene::NodeHandle handle = scene.createNode(
                modelNode.name.empty() ? "node" : modelNode.name, parentHandle);
            scene.setTransform(handle, modelNode.local);
            created[i] = handle;
            progressed = true;

            // Attach geometry. A node drawing several primitives gets a child
            // per extra primitive, since a Node carries one mesh attachment.
            for (std::size_t p = 0; p < modelNode.partIndices.size(); ++p) {
                const int partIndex = modelNode.partIndices[p];
                if (partIndex < 0 ||
                    partIndex >= static_cast<int>(model.parts.size())) {
                    continue;
                }
                const ModelPart& part =
                    model.parts[static_cast<std::size_t>(partIndex)];

                scene::MeshAttachment attachment;
                attachment.mesh = part.mesh;
                attachment.material = part.material;

                if (p == 0) {
                    scene.node(handle)->mesh = attachment;
                } else {
                    const scene::NodeHandle extra =
                        scene.createNode(modelNode.name + "_prim", handle);
                    scene.node(extra)->mesh = attachment;
                }
            }
        }
    }

    return root;
}

} // namespace lumina::assets
