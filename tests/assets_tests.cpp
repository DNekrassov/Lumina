#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/assets/resource_manager.hpp"
#include "lumina/assets/upload_queue.hpp"
#include "lumina/rhi/device.hpp"

#include <chrono>
#include <string>
#include <thread>

#ifndef LUMINA_ASSETS_DIR
#define LUMINA_ASSETS_DIR "assets"
#endif

using namespace lumina;

namespace {

/// A no-op IDevice that hands back unique fake handles and counts calls.
///
/// This exists because the whole asset pipeline — parse, decode, upload,
/// state transitions — can then be exercised with no window, no GL context and
/// no GPU. That it is even possible is a property of the RHI being a genuine
/// interface rather than a thin wrapper over GL.
class MockDevice final : public rhi::IDevice {
public:
    int buffersCreated = 0;
    int texturesCreated = 0;
    int buffersDestroyed = 0;
    int texturesDestroyed = 0;

    void beginFrame() override {}
    void clear(const rhi::Rgba&) override {}
    void present() override {}
    rhi::Extent2D framebufferSize() const override { return {1280, 720}; }

    rhi::BufferHandle createBuffer(const rhi::BufferDesc&) override {
        ++buffersCreated;
        return rhi::BufferHandle{nextIndex_++, 1};
    }
    rhi::ShaderHandle createShader(const rhi::ShaderDesc&) override {
        return rhi::ShaderHandle{nextIndex_++, 1};
    }
    rhi::PipelineHandle createPipeline(const rhi::PipelineDesc&) override {
        return rhi::PipelineHandle{nextIndex_++, 1};
    }
    rhi::TextureHandle createTexture(const rhi::TextureDesc&) override {
        ++texturesCreated;
        return rhi::TextureHandle{nextIndex_++, 1};
    }
    rhi::RenderTargetHandle
    createRenderTarget(const rhi::RenderTargetDesc&) override {
        return rhi::RenderTargetHandle{nextIndex_++, 1};
    }

    void destroyBuffer(rhi::BufferHandle) override { ++buffersDestroyed; }
    void destroyShader(rhi::ShaderHandle) override {}
    void destroyPipeline(rhi::PipelineHandle) override {}
    void destroyTexture(rhi::TextureHandle) override { ++texturesDestroyed; }
    void destroyRenderTarget(rhi::RenderTargetHandle) override {}

    void updateBuffer(rhi::BufferHandle, const void*, std::size_t,
                      std::size_t) override {}
    void resizeRenderTarget(rhi::RenderTargetHandle, int, int) override {}
    rhi::TextureHandle
    renderTargetColor(rhi::RenderTargetHandle) const override {
        return rhi::TextureHandle::invalid();
    }
    void beginRenderPass(rhi::RenderTargetHandle) override {}
    void endRenderPass() override {}
    std::uint64_t nativeTextureId(rhi::TextureHandle) const override {
        return 0;
    }

    void bindPipeline(rhi::PipelineHandle) override {}
    void bindVertexBuffer(rhi::BufferHandle, std::uint32_t) override {}
    void bindIndexBuffer(rhi::BufferHandle, rhi::IndexType) override {}
    void bindUniformBuffer(rhi::BufferHandle, std::uint32_t) override {}
    void bindTexture(rhi::TextureHandle, std::uint32_t) override {}
    std::vector<rhi::UniformInfo>
    reflectUniforms(rhi::ShaderHandle) override {
        return {};
    }
    void setUniform(int, rhi::UniformType, const void*) override {}
    std::string lastShaderCompileLog() const override { return {}; }
    void draw(std::uint32_t, std::uint32_t) override {}
    void drawIndexed(std::uint32_t, std::uint32_t) override {}

private:
    std::uint32_t nextIndex_ = 1;
};

std::string sampleModelPath() {
    return std::string(LUMINA_ASSETS_DIR) + "/models/torus.gltf";
}

/// Spin until the async load has produced an upload task, or give up.
bool waitForUpload(assets::ResourceManager& resources, int timeoutMs = 5000) {
    for (int i = 0; i < timeoutMs; ++i) {
        if (resources.pendingUploads() > 0) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

} // namespace

// ------------------------------------------------------------ upload queue --

TEST_CASE("UploadQueue runs tasks in order on drain") {
    MockDevice device;
    assets::UploadQueue queue;

    std::vector<int> order;
    for (int i = 0; i < 4; ++i) {
        queue.push([&order, i](rhi::IDevice&) { order.push_back(i); });
    }
    CHECK(queue.pending() == 4);

    const std::size_t ran = queue.drain(device, 1000.0); // generous budget
    CHECK(ran == 4);
    CHECK(queue.pending() == 0);
    REQUIRE(order.size() == 4);
    for (int i = 0; i < 4; ++i) {
        CHECK(order[static_cast<std::size_t>(i)] == i);
    }
}

TEST_CASE("UploadQueue always makes progress even with a zero budget") {
    MockDevice device;
    assets::UploadQueue queue;
    int ranCount = 0;
    queue.push([&ranCount](rhi::IDevice&) { ++ranCount; });
    queue.push([&ranCount](rhi::IDevice&) { ++ranCount; });

    // A zero budget must still run one task, or the queue would never drain.
    const std::size_t ran = queue.drain(device, 0.0);
    CHECK(ran == 1);
    CHECK(ranCount == 1);
    CHECK(queue.pending() == 1); // the rest rolls over to the next frame
}

TEST_CASE("UploadQueue stops once the time budget is spent") {
    MockDevice device;
    assets::UploadQueue queue;

    // Each task costs ~5ms, so a 12ms budget should not consume all ten.
    for (int i = 0; i < 10; ++i) {
        queue.push([](rhi::IDevice&) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        });
    }
    const std::size_t ran = queue.drain(device, 12.0);
    CHECK(ran >= 1);
    CHECK(ran < 10); // the point: a burst cannot monopolise a frame
    CHECK(queue.pending() > 0);
}

// -------------------------------------------------------- resource manager --

TEST_CASE("loading the same path twice returns the same handle (dedup)") {
    assets::ResourceManager resources;
    const auto a = resources.loadModel(sampleModelPath());
    const auto b = resources.loadModel(sampleModelPath());
    CHECK(a == b);
}

TEST_CASE("a freshly requested asset is Pending and exposes no data") {
    assets::ResourceManager resources;
    const auto handle = resources.loadModel(sampleModelPath());

    // The handle is valid immediately — that is the point of handles over
    // pointers — but nothing is behind it yet.
    CHECK(handle.isValid());
    CHECK(resources.modelState(handle) == assets::AssetState::Pending);
    CHECK(resources.model(handle) == nullptr);
}

TEST_CASE("the full async path takes a real glTF file to Ready") {
    MockDevice device;
    assets::ResourceManager resources;

    const auto handle = resources.loadModel(sampleModelPath());
    REQUIRE(waitForUpload(resources)); // worker finished decoding

    // Until the main thread drains, the asset is still Pending — uploads never
    // happen on the worker.
    CHECK(resources.modelState(handle) == assets::AssetState::Pending);

    resources.drainUploads(device, 1000.0);

    CHECK(resources.modelState(handle) == assets::AssetState::Ready);
    const assets::Model* model = resources.model(handle);
    REQUIRE(model != nullptr);
    CHECK(model->parts.size() == 1);          // the torus is one primitive
    CHECK(device.buffersCreated >= 2);        // vertex + index
    CHECK(model->boundsRadius() > 0.0f);      // bounds were computed
    CHECK(resources.modelDecodeMs(handle) >= 0.0);

    resources.destroyAll(device);
    CHECK(device.buffersDestroyed >= 2);
}

TEST_CASE("the loaded node tree agrees with each part's world transform") {
    // Transforms are no longer baked into vertices: the hierarchy is preserved
    // and each part records its node's accumulated matrix for flat consumers.
    // Walking the tree by hand must reproduce that matrix, or the scene path and
    // the flat path would disagree about where geometry belongs.
    MockDevice device;
    assets::ResourceManager resources;

    const auto handle = resources.loadModel(sampleModelPath());
    REQUIRE(waitForUpload(resources));
    resources.drainUploads(device, 1000.0);

    const assets::Model* model = resources.model(handle);
    REQUIRE(model != nullptr);
    REQUIRE_FALSE(model->nodes.empty());

    for (std::size_t i = 0; i < model->nodes.size(); ++i) {
        const assets::ModelNode& node = model->nodes[i];

        // Accumulate this node's chain up to the root.
        lumina::core::mat4 expected = node.local.localMatrix();
        for (int p = node.parent; p >= 0;) {
            const assets::ModelNode& ancestor =
                model->nodes[static_cast<std::size_t>(p)];
            expected = ancestor.local.localMatrix() * expected;
            p = ancestor.parent;
        }

        for (int partIndex : node.partIndices) {
            REQUIRE(partIndex >= 0);
            REQUIRE(partIndex < static_cast<int>(model->parts.size()));
            const auto& recorded =
                model->parts[static_cast<std::size_t>(partIndex)].worldTransform;
            for (int c = 0; c < 4; ++c) {
                for (int r = 0; r < 4; ++r) {
                    CHECK(recorded[c][r] ==
                          doctest::Approx(expected[c][r]).epsilon(1e-3));
                }
            }
        }
    }

    resources.destroyAll(device);
}

TEST_CASE("a missing file resolves to Failed, not a crash or a hang") {
    MockDevice device;
    assets::ResourceManager resources;

    const auto handle = resources.loadModel("does/not/exist.gltf");
    REQUIRE(waitForUpload(resources));
    resources.drainUploads(device, 1000.0);

    CHECK(resources.modelState(handle) == assets::AssetState::Failed);
    CHECK(resources.model(handle) == nullptr);
}

TEST_CASE("the white fallback texture is created once and reused") {
    MockDevice device;
    assets::ResourceManager resources;

    const auto first = resources.whiteTexture(device);
    const auto second = resources.whiteTexture(device);
    CHECK(first == second);
    CHECK(device.texturesCreated == 1);
}
