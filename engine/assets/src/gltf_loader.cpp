#include "gltf_loader.hpp"

#include "image_loader.hpp"
#include "lumina/core/log.hpp"

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>

namespace lumina::assets {

namespace {

/// RAII wrapper so every early return frees the parsed document.
struct GltfDocument {
    cgltf_data* data = nullptr;
    ~GltfDocument() {
        if (data != nullptr) {
            cgltf_free(data);
        }
    }
};

/// Read a float accessor into a flat vector, `components` floats per element.
///
/// cgltf_accessor_read_float handles the parts of glTF that are easy to get
/// wrong by hand: byte strides, normalized integer formats, and sparse
/// accessors. That is precisely the plumbing worth delegating.
std::vector<float> readFloats(const cgltf_accessor* accessor, int components) {
    std::vector<float> out;
    if (accessor == nullptr) {
        return out;
    }
    out.resize(accessor->count * static_cast<std::size_t>(components));
    for (std::size_t i = 0; i < accessor->count; ++i) {
        cgltf_accessor_read_float(accessor, i,
                                  &out[i * static_cast<std::size_t>(components)],
                                  static_cast<cgltf_size>(components));
    }
    return out;
}

/// Locate a primitive attribute by semantic (POSITION/NORMAL/TEXCOORD_0).
const cgltf_accessor* findAttribute(const cgltf_primitive& primitive,
                                    cgltf_attribute_type type, int index = 0) {
    for (cgltf_size i = 0; i < primitive.attributes_count; ++i) {
        const cgltf_attribute& attribute = primitive.attributes[i];
        if (attribute.type == type && attribute.index == index) {
            return attribute.data;
        }
    }
    return nullptr;
}

/// Decode a glTF image, whether it lives in a separate file, an embedded
/// buffer view (typical for .glb), or a base64 data URI.
std::optional<ImageData> decodeGltfImage(const cgltf_image& image,
                                         const std::filesystem::path& baseDir) {
    if (image.buffer_view != nullptr) {
        const cgltf_buffer_view* view = image.buffer_view;
        const auto* bytes = static_cast<const std::uint8_t*>(view->buffer->data);
        if (bytes == nullptr) {
            return std::nullopt;
        }
        return decodeImageMemory(bytes + view->offset, view->size);
    }

    if (image.uri == nullptr) {
        return std::nullopt;
    }

    const std::string uri = image.uri;
    if (uri.rfind("data:", 0) == 0) {
        // Embedded base64: cgltf can decode the payload after the comma.
        const auto comma = uri.find(',');
        if (comma == std::string::npos) {
            return std::nullopt;
        }
        void* decoded = nullptr;
        cgltf_options options{};
        const std::string payload = uri.substr(comma + 1);
        // Rough upper bound; base64 expands 4 chars -> 3 bytes.
        const cgltf_size capacity = (payload.size() / 4) * 3 + 3;
        if (cgltf_load_buffer_base64(&options, capacity, payload.c_str(),
                                     &decoded) != cgltf_result_success) {
            return std::nullopt;
        }
        auto result = decodeImageMemory(static_cast<std::uint8_t*>(decoded),
                                        capacity);
        free(decoded);
        return result;
    }

    // Relative file path: resolve against the glTF's own directory.
    return decodeImageFile((baseDir / uri).string());
}

/// Map glTF's PBR parameters onto our Blinn-Phong material.
///
/// This is an approximation, not a conversion: the engine shades with
/// Blinn-Phong, which has no physical basis for roughness. Smoother surfaces
/// get a tighter specular lobe, which reads correctly even though the maths
/// differs from real PBR. (Actual PBR is a staged later option.)
float roughnessToShininess(float roughness) {
    const float smoothness = std::clamp(1.0f - roughness, 0.0f, 1.0f);
    return 2.0f + smoothness * smoothness * 126.0f; // ~2 .. 128
}

/// Specular reflectance for a Blinn-Phong material derived from glTF's
/// metallic/roughness pair.
///
/// This matters more than it looks. Blinn-Phong's specular term is ADDED on top
/// of the diffuse, so leaving it at white means every surface gets a bright
/// white highlight regardless of its material — and because a rough surface
/// maps to a very low exponent, that highlight is broad enough to wash the
/// albedo out across the whole model. Rough surfaces need LESS specular, not a
/// wider one.
///
///   - dielectrics (metallic 0) reflect only ~4% at normal incidence
///   - metals (metallic 1) tint their reflection with the base colour
///   - the whole term fades out as roughness rises, since a fully rough surface
///     has no coherent highlight at all
core::vec3 specularFromPbr(core::vec3 baseColor, float metallic,
                           float roughness) {
    const float m = std::clamp(metallic, 0.0f, 1.0f);
    const float smoothness = std::clamp(1.0f - roughness, 0.0f, 1.0f);
    const core::vec3 dielectric{0.04f, 0.04f, 0.04f};
    return core::lerp(dielectric, baseColor, m) * (smoothness * smoothness);
}

} // namespace

std::optional<ModelData> loadGltf(const std::string& path) {
    cgltf_options options{};
    GltfDocument document;

    if (cgltf_parse_file(&options, path.c_str(), &document.data) !=
        cgltf_result_success) {
        LUM_LOG_ERROR("glTF parse failed: {}", path);
        return std::nullopt;
    }
    // Pulls in external .bin files and decodes embedded base64 buffers.
    if (cgltf_load_buffers(&options, document.data, path.c_str()) !=
        cgltf_result_success) {
        LUM_LOG_ERROR("glTF buffer load failed: {}", path);
        return std::nullopt;
    }
    if (cgltf_validate(document.data) != cgltf_result_success) {
        LUM_LOG_WARN("glTF failed validation (loading anyway): {}", path);
    }

    const std::filesystem::path baseDir =
        std::filesystem::path(path).parent_path();

    ModelData model;
    auto lo = std::numeric_limits<float>::max();
    auto hi = std::numeric_limits<float>::lowest();
    core::vec3 boundsMin{lo, lo, lo};
    core::vec3 boundsMax{hi, hi, hi};
    bool anyVertices = false;

    const cgltf_data& data = *document.data;

    // Walk NODES, not meshes: a glTF places geometry through the node
    // hierarchy, and exporters routinely put a root rotation there (e.g. the
    // Z-up -> Y-up fix Sketchfab emits). Iterating meshes directly would ignore
    // all of it and render everything at the origin in the wrong orientation.
    //
    // The hierarchy is RECORDED, not baked into vertices: vertices keep their
    // authored local coordinates and each node's transform is kept alongside,
    // so the model can become a real scene subtree that is re-posable at
    // runtime. `world` is also accumulated per node for consumers that just
    // want a flat list of parts.
    model.nodes.reserve(data.nodes_count);
    for (cgltf_size n = 0; n < data.nodes_count; ++n) {
        const cgltf_node& node = data.nodes[n];

        ModelNodeData nodeData;
        nodeData.name = node.name ? node.name : "";
        nodeData.parent =
            node.parent ? static_cast<int>(cgltf_node_index(&data, node.parent))
                        : -1;

        // Local TRS, then the accumulated world matrix for flat consumers.
        cgltf_float localValues[16];
        cgltf_node_transform_local(&node, localValues);
        core::mat4 localMatrix;
        cgltf_float worldValues[16];
        cgltf_node_transform_world(&node, worldValues);
        core::mat4 world;
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                // Both cgltf and our mat4 are column-major, so this is a
                // straight copy rather than a transpose.
                localMatrix[c][r] = localValues[c * 4 + r];
                world[c][r] = worldValues[c * 4 + r];
            }
        }
        nodeData.local = scene::Transform::fromMatrix(localMatrix);
        nodeData.world = world;
        model.nodes.push_back(std::move(nodeData));

        if (node.mesh == nullptr) {
            continue; // joints, cameras, empties: kept as nodes, draw nothing
        }

        // Bounds are still computed in world space, so camera framing works
        // without instantiating the model first.
        const core::mat4 normalXform = core::normalMatrix(world);

        const cgltf_mesh& mesh = *node.mesh;
        for (cgltf_size p = 0; p < mesh.primitives_count; ++p) {
            const cgltf_primitive& primitive = mesh.primitives[p];
            if (primitive.type != cgltf_primitive_type_triangles) {
                LUM_LOG_WARN("skipping non-triangle primitive in {}", path);
                continue;
            }

            const cgltf_accessor* positions =
                findAttribute(primitive, cgltf_attribute_type_position);
            if (positions == nullptr) {
                continue; // POSITION is mandatory for anything drawable
            }
            const cgltf_accessor* normals =
                findAttribute(primitive, cgltf_attribute_type_normal);
            const cgltf_accessor* uvs =
                findAttribute(primitive, cgltf_attribute_type_texcoord);

            const std::vector<float> posData = readFloats(positions, 3);
            const std::vector<float> nrmData = readFloats(normals, 3);
            const std::vector<float> uvData = readFloats(uvs, 2);

            MeshData meshData;
            meshData.vertices.reserve(positions->count);
            for (std::size_t i = 0; i < positions->count; ++i) {
                const core::vec3 localPos{posData[i * 3], posData[i * 3 + 1],
                                          posData[i * 3 + 2]};
                // Missing normals would leave the surface unshadable; a
                // constant up-normal at least keeps it visible.
                const core::vec3 localNormal =
                    (nrmData.size() >= (i + 1) * 3)
                        ? core::vec3{nrmData[i * 3], nrmData[i * 3 + 1],
                                     nrmData[i * 3 + 2]}
                        : core::vec3{0.0f, 1.0f, 0.0f};

                renderer::Vertex vertex;
                // Vertices stay in their AUTHORED LOCAL space — the node's
                // transform is recorded separately rather than multiplied in.
                vertex.position = localPos;
                vertex.normal = (core::lengthSquared(localNormal) > 0.0f)
                                    ? core::normalize(localNormal)
                                    : core::vec3{0.0f, 1.0f, 0.0f};
                vertex.uv = (uvData.size() >= (i + 1) * 2)
                                ? core::vec2{uvData[i * 2], uvData[i * 2 + 1]}
                                : core::vec2{0.0f, 0.0f};
                meshData.vertices.push_back(vertex);

                // Bounds ARE world-space, so camera framing works whether or not
                // the model is instantiated into a scene.
                const core::vec3 worldPos =
                    (world * core::vec4{localPos, 1.0f}).xyz();
                boundsMin = {std::min(boundsMin.x, worldPos.x),
                             std::min(boundsMin.y, worldPos.y),
                             std::min(boundsMin.z, worldPos.z)};
                boundsMax = {std::max(boundsMax.x, worldPos.x),
                             std::max(boundsMax.y, worldPos.y),
                             std::max(boundsMax.z, worldPos.z)};
                anyVertices = true;
            }

            if (primitive.indices != nullptr) {
                meshData.indices.reserve(primitive.indices->count);
                for (std::size_t i = 0; i < primitive.indices->count; ++i) {
                    meshData.indices.push_back(static_cast<std::uint32_t>(
                        cgltf_accessor_read_index(primitive.indices, i)));
                }
            } else {
                // Non-indexed primitive: synthesise a trivial index list so the
                // renderer only ever has one draw path.
                meshData.indices.resize(meshData.vertices.size());
                for (std::size_t i = 0; i < meshData.indices.size(); ++i) {
                    meshData.indices[i] = static_cast<std::uint32_t>(i);
                }
            }

            MaterialData materialData;
            if (primitive.material != nullptr) {
                const cgltf_material& material = *primitive.material;
                if (material.has_pbr_metallic_roughness) {
                    const auto& pbr = material.pbr_metallic_roughness;
                    materialData.baseColor = {pbr.base_color_factor[0],
                                              pbr.base_color_factor[1],
                                              pbr.base_color_factor[2]};
                    materialData.shininess =
                        roughnessToShininess(pbr.roughness_factor);
                    materialData.specularColor =
                        specularFromPbr(materialData.baseColor,
                                        pbr.metallic_factor,
                                        pbr.roughness_factor);
                    if (pbr.base_color_texture.texture != nullptr &&
                        pbr.base_color_texture.texture->image != nullptr) {
                        materialData.baseColorImage = decodeGltfImage(
                            *pbr.base_color_texture.texture->image, baseDir);
                    }
                }
            }

            // Record which primitive this node draws, so instantiation can
            // attach the right mesh to the right node.
            model.nodes.back().partIndices.push_back(
                static_cast<int>(model.parts.size()));
            model.parts.emplace_back(std::move(meshData),
                                     std::move(materialData));
        }
    }

    if (model.parts.empty()) {
        LUM_LOG_ERROR("glTF contained no drawable triangle primitives: {}", path);
        return std::nullopt;
    }

    if (anyVertices) {
        model.boundsMin = boundsMin;
        model.boundsMax = boundsMax;
    }

    LUM_LOG_INFO("glTF decoded: {} ({} primitive(s))", path, model.parts.size());
    return model;
}

} // namespace lumina::assets
