#pragma once

#include "lumina/assets/model.hpp"
#include "lumina/assets/upload_queue.hpp"
#include "lumina/core/load_worker.hpp"
#include "lumina/core/slot_map.hpp"

#include <cstddef>
#include <string>
#include <unordered_map>

namespace lumina::rhi {
class IDevice;
}

namespace lumina::assets {

/// Loads assets asynchronously and owns the resulting GPU resources.
///
/// THREADING MODEL — the whole design follows from one constraint: the GL
/// context is thread-affine, so every `gl*` call must happen on the main thread.
///
///   main thread                          load worker
///   ───────────                          ───────────
///   loadModel(path)  ───────────────▶    read file, parse glTF, decode images
///     returns a handle immediately         (pure CPU work; never touches the
///     (state = Pending)                     device, a SlotMap, or GL)
///                                              │
///   drainUploads(device, budget) ◀────────  push an upload task
///     runs tasks: creates GPU resources,
///     fills the asset, marks it Ready
///
/// Because *all* slot-map mutation happens on the main thread, the slot maps
/// need no locking — the only synchronised structure is the UploadQueue itself.
///
/// Owned by the Engine and injected where needed; never a singleton.
class ResourceManager {
public:
    ResourceManager();
    ~ResourceManager();

    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;

    /// Begin loading a model. Returns immediately with a Pending handle.
    /// Loading the same path twice returns the SAME handle and does not decode
    /// again — the cache is the reason this is a manager rather than a free
    /// function.
    ModelHandle loadModel(const std::string& path);

    /// Begin loading a standalone image file as a texture. Same semantics.
    TextureHandle loadTexture(const std::string& path);

    AssetState modelState(ModelHandle handle) const;
    AssetState textureState(TextureHandle handle) const;

    /// The loaded model, or nullptr while Pending/Failed.
    const Model* model(ModelHandle handle) const;
    /// The GPU texture, or an invalid handle while Pending/Failed.
    rhi::TextureHandle texture(TextureHandle handle) const;

    /// How long the worker spent decoding this model (milliseconds).
    double modelDecodeMs(ModelHandle handle) const;

    /// Run queued GPU-creation work on the main thread, bounded by `budgetMs`.
    /// Called once per frame by the Engine. Returns how many uploads ran.
    std::size_t drainUploads(rhi::IDevice& device, double budgetMs);

    /// Uploads decoded and waiting for a slot in the budget.
    std::size_t pendingUploads() const { return uploads_.pending(); }
    /// Loads still queued or decoding on the worker.
    std::size_t pendingLoads() const { return worker_.pending(); }

    /// Release every GPU resource. Must be called while the device is still
    /// alive — the Engine does this during teardown.
    void destroyAll(rhi::IDevice& device);

    /// A 1x1 opaque white texture, created on demand. Materials without a
    /// base-color texture use it so the shader always has something to sample
    /// and `baseColor` alone controls the result.
    rhi::TextureHandle whiteTexture(rhi::IDevice& device);

private:
    core::SlotMap<ModelAsset> models_;
    core::SlotMap<TextureAsset> textures_;

    // path -> handle, so a repeated load is free.
    std::unordered_map<std::string, ModelHandle> modelCache_;
    std::unordered_map<std::string, TextureHandle> textureCache_;

    UploadQueue uploads_;
    rhi::TextureHandle whiteTexture_;

    // Declared last so it is destroyed FIRST: the worker must stop before the
    // queues and maps it references go away.
    core::LoadWorker worker_;
};

} // namespace lumina::assets
