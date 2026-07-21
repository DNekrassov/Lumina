#include "lumina/assets/resource_manager.hpp"

#include "gltf_loader.hpp"
#include "image_loader.hpp"
#include "lumina/core/log.hpp"
#include "lumina/renderer/mesh.hpp"
#include "lumina/rhi/device.hpp"

#include <chrono>
#include <cstdint>
#include <limits>
#include <utility>

namespace lumina::assets {

namespace {

/// Create a GPU texture from decoded RGBA8 pixels. MAIN THREAD ONLY.
rhi::TextureHandle uploadImage(rhi::IDevice& device, const ImageData& image) {
    rhi::TextureDesc desc;
    desc.width = image.width;
    desc.height = image.height;
    desc.format = rhi::TextureFormat::RGBA8;
    desc.data = image.pixels.data();
    desc.filter = rhi::TextureFilter::Linear;
    desc.wrap = rhi::TextureWrap::Repeat;
    return device.createTexture(desc);
}

/// Upload geometry, narrowing to 16-bit indices when the mesh is small enough
/// to halve index bandwidth.
renderer::Mesh uploadMesh(rhi::IDevice& device, const MeshData& data) {
    constexpr std::uint32_t kMax16 = std::numeric_limits<std::uint16_t>::max();
    if (data.vertices.size() <= kMax16) {
        std::vector<std::uint16_t> narrow;
        narrow.reserve(data.indices.size());
        for (std::uint32_t index : data.indices) {
            narrow.push_back(static_cast<std::uint16_t>(index));
        }
        return renderer::createMesh(device, data.vertices, narrow);
    }
    return renderer::createMesh(device, data.vertices, data.indices);
}

} // namespace

ResourceManager::ResourceManager() = default;

ResourceManager::~ResourceManager() {
    // Stop accepting/handing back work before the queues die. GPU resources are
    // released separately via destroyAll(), which needs a live device.
    uploads_.close();
}

ModelHandle ResourceManager::loadModel(const std::string& path) {
    if (auto it = modelCache_.find(path); it != modelCache_.end()) {
        return it->second; // dedup: no second decode, same handle
    }

    ModelAsset asset;
    asset.state = AssetState::Pending;
    asset.path = path;
    const ModelHandle handle = models_.insert(std::move(asset));
    modelCache_.emplace(path, handle);

    // Everything inside this lambda runs on the WORKER thread: pure CPU decode.
    worker_.submit([this, path, handle] {
        const auto start = std::chrono::steady_clock::now();
        std::optional<ModelData> decoded = loadGltf(path);
        const double decodeMs =
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start)
                .count();

        // ...and everything inside THIS lambda runs back on the MAIN thread,
        // where touching the device and the slot maps is legal.
        uploads_.push([this, handle, decodeMs,
                       decoded = std::move(decoded)](rhi::IDevice& device) {
            ModelAsset* asset = models_.get(handle);
            if (asset == nullptr) {
                return; // erased while loading
            }
            asset->decodeMs = decodeMs;

            if (!decoded.has_value()) {
                asset->state = AssetState::Failed;
                return;
            }

            for (const auto& [meshData, materialData] : decoded->parts) {
                ModelPart part;
                part.mesh = uploadMesh(device, meshData);
                const rhi::TextureHandle albedo =
                    materialData.baseColorImage.has_value()
                        ? uploadImage(device, *materialData.baseColorImage)
                        : whiteTexture(device);
                // Build the data-driven material from the decoded PBR-derived
                // values — the factory needs no GL, so this stays upload-safe.
                part.material = renderer::standardMaterial(
                    materialData.baseColor, materialData.specularColor,
                    materialData.shininess, albedo);
                asset->model.parts.push_back(part);
            }

            // Carry the hierarchy across, and stamp each part with the world
            // transform of the node that draws it (for consumers without a
            // scene graph).
            for (const ModelNodeData& nodeData : decoded->nodes) {
                ModelNode node;
                node.name = nodeData.name;
                node.local = nodeData.local;
                node.parent = nodeData.parent;
                node.partIndices = nodeData.partIndices;
                asset->model.nodes.push_back(std::move(node));

                for (int partIndex : nodeData.partIndices) {
                    if (partIndex >= 0 &&
                        partIndex <
                            static_cast<int>(asset->model.parts.size())) {
                        asset->model.parts[static_cast<std::size_t>(partIndex)]
                            .worldTransform = nodeData.world;
                    }
                }
            }
            asset->model.boundsMin = decoded->boundsMin;
            asset->model.boundsMax = decoded->boundsMax;
            asset->state = AssetState::Ready;

            LUM_LOG_INFO("model ready: {} ({} part(s), decoded in {:.1f} ms)",
                         asset->path, asset->model.parts.size(), decodeMs);
        });
    });

    return handle;
}

TextureHandle ResourceManager::loadTexture(const std::string& path) {
    if (auto it = textureCache_.find(path); it != textureCache_.end()) {
        return it->second;
    }

    TextureAsset asset;
    asset.state = AssetState::Pending;
    asset.path = path;
    const TextureHandle handle = textures_.insert(std::move(asset));
    textureCache_.emplace(path, handle);

    worker_.submit([this, path, handle] {
        std::optional<ImageData> decoded = decodeImageFile(path); // worker
        uploads_.push([this, handle,
                       decoded = std::move(decoded)](rhi::IDevice& device) {
            TextureAsset* asset = textures_.get(handle);
            if (asset == nullptr) {
                return;
            }
            if (!decoded.has_value()) {
                asset->state = AssetState::Failed;
                return;
            }
            asset->texture = uploadImage(device, *decoded);
            asset->state = AssetState::Ready;
            LUM_LOG_INFO("texture ready: {} ({}x{})", asset->path,
                         decoded->width, decoded->height);
        });
    });

    return handle;
}

AssetState ResourceManager::modelState(ModelHandle handle) const {
    const ModelAsset* asset = models_.get(handle);
    return asset ? asset->state : AssetState::Failed;
}

AssetState ResourceManager::textureState(TextureHandle handle) const {
    const TextureAsset* asset = textures_.get(handle);
    return asset ? asset->state : AssetState::Failed;
}

const Model* ResourceManager::model(ModelHandle handle) const {
    const ModelAsset* asset = models_.get(handle);
    if (asset == nullptr || asset->state != AssetState::Ready) {
        return nullptr;
    }
    return &asset->model;
}

rhi::TextureHandle ResourceManager::texture(TextureHandle handle) const {
    const TextureAsset* asset = textures_.get(handle);
    if (asset == nullptr || asset->state != AssetState::Ready) {
        return rhi::TextureHandle::invalid();
    }
    return asset->texture;
}

double ResourceManager::modelDecodeMs(ModelHandle handle) const {
    const ModelAsset* asset = models_.get(handle);
    return asset ? asset->decodeMs : 0.0;
}

std::size_t ResourceManager::drainUploads(rhi::IDevice& device,
                                          double budgetMs) {
    return uploads_.drain(device, budgetMs);
}

rhi::TextureHandle ResourceManager::whiteTexture(rhi::IDevice& device) {
    if (!whiteTexture_.isValid()) {
        const std::uint32_t pixel = 0xFFFFFFFFu;
        rhi::TextureDesc desc;
        desc.width = 1;
        desc.height = 1;
        desc.format = rhi::TextureFormat::RGBA8;
        desc.data = &pixel;
        desc.filter = rhi::TextureFilter::Nearest;
        whiteTexture_ = device.createTexture(desc);
    }
    return whiteTexture_;
}

void ResourceManager::destroyAll(rhi::IDevice& device) {
    models_.forEach([&](ModelAsset& asset) {
        for (ModelPart& part : asset.model.parts) {
            renderer::destroyMesh(device, part.mesh);
            // Skip the shared white fallback — it is owned by the manager and
            // freed once below, so destroying it per-part would double-free.
            if (part.material.albedo.isValid() &&
                part.material.albedo != whiteTexture_) {
                device.destroyTexture(part.material.albedo);
            }
            part.material.albedo = rhi::TextureHandle::invalid();
        }
        asset.model.parts.clear();
    });
    textures_.forEach([&device](TextureAsset& asset) {
        if (asset.texture.isValid()) {
            device.destroyTexture(asset.texture);
            asset.texture = rhi::TextureHandle::invalid();
        }
    });
    if (whiteTexture_.isValid()) {
        device.destroyTexture(whiteTexture_);
        whiteTexture_ = rhi::TextureHandle::invalid();
    }
    models_.clear();
    textures_.clear();
    modelCache_.clear();
    textureCache_.clear();
}

} // namespace lumina::assets
