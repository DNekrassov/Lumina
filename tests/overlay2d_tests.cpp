#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/overlay2d/font.hpp"
#include "lumina/overlay2d/sprite_batch.hpp"
#include "lumina/rhi/device.hpp"

#include <string>
#include <vector>

#ifndef LUMINA_ASSETS_DIR
#define LUMINA_ASSETS_DIR "assets"
#endif

using namespace lumina;

namespace {

/// A no-op IDevice that hands back unique fake handles and records draws.
///
/// The whole point of the SpriteBatch is that it emits FEWER draw calls than
/// quads. Verifying that needs to observe the draw calls actually reaching the
/// device, not just trust the batch's own counter — so this mock logs every
/// drawIndexed and the texture bound before it. That the batch can be exercised
/// with no window or GL context is, again, the RHI being a real interface.
class MockDevice final : public rhi::IDevice {
public:
    /// One entry per drawIndexed, recording the texture bound at that point.
    std::vector<rhi::TextureHandle> draws;

    void beginFrame() override {}
    void clear(const rhi::Rgba&) override {}
    void present() override {}
    rhi::Extent2D framebufferSize() const override { return {1280, 720}; }

    rhi::BufferHandle createBuffer(const rhi::BufferDesc&) override {
        return rhi::BufferHandle{nextIndex_++, 1};
    }
    rhi::ShaderHandle createShader(const rhi::ShaderDesc&) override {
        return rhi::ShaderHandle{nextIndex_++, 1};
    }
    rhi::PipelineHandle createPipeline(const rhi::PipelineDesc&) override {
        return rhi::PipelineHandle{nextIndex_++, 1};
    }
    rhi::TextureHandle createTexture(const rhi::TextureDesc&) override {
        return rhi::TextureHandle{nextIndex_++, 1};
    }
    rhi::RenderTargetHandle
    createRenderTarget(const rhi::RenderTargetDesc&) override {
        return rhi::RenderTargetHandle{nextIndex_++, 1};
    }

    void destroyBuffer(rhi::BufferHandle) override {}
    void destroyShader(rhi::ShaderHandle) override {}
    void destroyPipeline(rhi::PipelineHandle) override {}
    void destroyTexture(rhi::TextureHandle) override {}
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
    void bindTexture(rhi::TextureHandle handle, std::uint32_t) override {
        lastTexture_ = handle;
    }
    std::vector<rhi::UniformInfo>
    reflectUniforms(rhi::ShaderHandle) override {
        return {};
    }
    void setUniform(int, rhi::UniformType, const void*) override {}
    std::string lastShaderCompileLog() const override { return {}; }
    void draw(std::uint32_t, std::uint32_t) override {}
    void drawIndexed(std::uint32_t, std::uint32_t) override {
        draws.push_back(lastTexture_);
    }

private:
    std::uint32_t nextIndex_ = 1;
    rhi::TextureHandle lastTexture_ = rhi::TextureHandle::invalid();
};

std::string fontPath() {
    return std::string(LUMINA_ASSETS_DIR) + "/fonts/DejaVuSansMono.ttf";
}

// Two distinct fake textures for batching tests. Any valid, unequal handles do.
const rhi::TextureHandle kTexA{100, 1};
const rhi::TextureHandle kTexB{200, 1};

} // namespace

// ------------------------------------------------------------- batching -----

TEST_CASE("quads sharing one texture cost a single draw call") {
    MockDevice device;
    overlay2d::SpriteBatch batch(device, 2048);

    batch.begin(1280, 720);
    for (int i = 0; i < 50; ++i) {
        batch.drawQuad(overlay2d::Rect{float(i) * 10, 0, 8, 8}, kTexA);
    }
    batch.end();

    // 50 quads, one texture -> exactly one flush, and the mock agrees.
    CHECK(batch.quadCount() == 50);
    CHECK(batch.drawCallCount() == 1);
    CHECK(device.draws.size() == 1);
    CHECK(device.draws.front() == kTexA);
}

TEST_CASE("solid-colour rects share the internal white texture") {
    MockDevice device;
    overlay2d::SpriteBatch batch(device, 2048);

    batch.begin(1280, 720);
    // drawRect and a textured drawQuad on whiteTexture would batch together, but
    // here we only care that N solid rects collapse to one draw.
    for (int i = 0; i < 10; ++i) {
        batch.drawRect(overlay2d::Rect{0, float(i) * 4, 100, 3},
                       core::vec4{1, 1, 1, 0.5f});
    }
    batch.end();

    CHECK(batch.quadCount() == 10);
    CHECK(batch.drawCallCount() == 1);
    CHECK(device.draws.size() == 1);
}

TEST_CASE("switching textures forces a flush per switch") {
    MockDevice device;
    overlay2d::SpriteBatch batch(device, 2048);

    batch.begin(1280, 720);
    // A, B, A, B — every draw sees a different texture than the last, so each
    // one flushes the previous quad: 4 quads -> 4 draws. This is exactly the
    // case that makes sorting HUD elements by texture worth doing.
    batch.drawQuad(overlay2d::Rect{0, 0, 8, 8}, kTexA);
    batch.drawQuad(overlay2d::Rect{8, 0, 8, 8}, kTexB);
    batch.drawQuad(overlay2d::Rect{16, 0, 8, 8}, kTexA);
    batch.drawQuad(overlay2d::Rect{24, 0, 8, 8}, kTexB);
    batch.end();

    CHECK(batch.quadCount() == 4);
    CHECK(batch.drawCallCount() == 4);
    REQUIRE(device.draws.size() == 4);
    CHECK(device.draws[0] == kTexA);
    CHECK(device.draws[1] == kTexB);
    CHECK(device.draws[2] == kTexA);
    CHECK(device.draws[3] == kTexB);
}

TEST_CASE("runs of the same texture batch; only real switches flush") {
    MockDevice device;
    overlay2d::SpriteBatch batch(device, 2048);

    batch.begin(1280, 720);
    // AAA BB A -> three runs -> three draws, not six.
    batch.drawQuad(overlay2d::Rect{0, 0, 8, 8}, kTexA);
    batch.drawQuad(overlay2d::Rect{8, 0, 8, 8}, kTexA);
    batch.drawQuad(overlay2d::Rect{16, 0, 8, 8}, kTexA);
    batch.drawQuad(overlay2d::Rect{24, 0, 8, 8}, kTexB);
    batch.drawQuad(overlay2d::Rect{32, 0, 8, 8}, kTexB);
    batch.drawQuad(overlay2d::Rect{40, 0, 8, 8}, kTexA);
    batch.end();

    CHECK(batch.quadCount() == 6);
    CHECK(batch.drawCallCount() == 3);
    CHECK(device.draws.size() == 3);
}

TEST_CASE("exceeding capacity flushes mid-run and keeps going") {
    MockDevice device;
    overlay2d::SpriteBatch batch(device, 4); // tiny buffer forces overflow

    batch.begin(1280, 720);
    // 10 quads, same texture, but only 4 fit per flush: ceil(10/4) = 3 draws.
    // Nothing is dropped — capacity overflow costs an extra flush, not geometry.
    for (int i = 0; i < 10; ++i) {
        batch.drawQuad(overlay2d::Rect{float(i) * 8, 0, 8, 8}, kTexA);
    }
    batch.end();

    CHECK(batch.quadCount() == 10);
    CHECK(batch.drawCallCount() == 3);
    CHECK(device.draws.size() == 3);
}

TEST_CASE("an empty overlay issues no draws") {
    MockDevice device;
    overlay2d::SpriteBatch batch(device, 2048);

    batch.begin(1280, 720);
    batch.end();

    CHECK(batch.quadCount() == 0);
    CHECK(batch.drawCallCount() == 0);
    CHECK(device.draws.empty());
}

TEST_CASE("counters reset each begin()") {
    MockDevice device;
    overlay2d::SpriteBatch batch(device, 2048);

    batch.begin(1280, 720);
    batch.drawQuad(overlay2d::Rect{0, 0, 8, 8}, kTexA);
    batch.end();
    CHECK(batch.quadCount() == 1);

    batch.begin(1280, 720);
    CHECK(batch.quadCount() == 0);
    CHECK(batch.drawCallCount() == 0);
    batch.end();
}

// ---------------------------------------------------------- font metrics ----

TEST_CASE("a real font bakes into an atlas and reports sane metrics") {
    MockDevice device;
    auto font = overlay2d::Font::loadFromFile(device, fontPath(), 24.0f);
    REQUIRE(font.has_value());

    CHECK(font->atlas().isValid());
    CHECK(font->lineHeight() > 0.0f);
    CHECK(font->ascent() > 0.0f);
    // Baseline sits below the top of the line but within it.
    CHECK(font->ascent() <= font->lineHeight());

    // Printable ASCII is baked; a control char and high byte are not.
    CHECK(font->glyph('A') != nullptr);
    CHECK(font->glyph(' ') != nullptr);
    CHECK(font->glyph('\n') == nullptr);
    CHECK(font->glyph(static_cast<char>(200)) == nullptr);

    font->destroy(device);
}

TEST_CASE("Font::measure sums advances and grows with length") {
    MockDevice device;
    auto font = overlay2d::Font::loadFromFile(device, fontPath(), 24.0f);
    REQUIRE(font.has_value());

    const float wEmpty = font->measure("").x;
    const float wA = font->measure("a").x;
    const float wAbc = font->measure("abc").x;
    const float wAbcd = font->measure("abcd").x;

    CHECK(wEmpty == doctest::Approx(0.0f));
    CHECK(wA > 0.0f);
    // Strictly monotonic: each extra printable glyph adds its advance.
    CHECK(wAbc > wA);
    CHECK(wAbcd > wAbc);

    // measure() is exactly the sum of per-glyph advances, nothing more.
    float sum = 0.0f;
    for (char c : std::string("abcd")) {
        sum += font->glyph(c)->advance;
    }
    CHECK(wAbcd == doctest::Approx(sum));

    // DejaVu Sans Mono is monospaced: every printable advance is identical.
    CHECK(font->glyph('i')->advance == doctest::Approx(font->glyph('W')->advance));

    // Height is the line height regardless of content.
    CHECK(font->measure("abc").y == doctest::Approx(font->lineHeight()));

    font->destroy(device);
}

TEST_CASE("measuring a larger pixel height yields wider text") {
    MockDevice device;
    auto small = overlay2d::Font::loadFromFile(device, fontPath(), 16.0f);
    auto large = overlay2d::Font::loadFromFile(device, fontPath(), 32.0f);
    REQUIRE(small.has_value());
    REQUIRE(large.has_value());

    CHECK(large->measure("Hello").x > small->measure("Hello").x);
    CHECK(large->lineHeight() > small->lineHeight());

    small->destroy(device);
    large->destroy(device);
}

TEST_CASE("a missing font file resolves to nullopt, not a crash") {
    MockDevice device;
    auto font =
        overlay2d::Font::loadFromFile(device, "does/not/exist.ttf", 24.0f);
    CHECK_FALSE(font.has_value());
}
