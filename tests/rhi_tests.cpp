#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/rhi/resources.hpp"

#include <type_traits>

using namespace lumina::rhi;

TEST_CASE("vertex format component counts and byte sizes") {
    CHECK(vertexFormatComponents(VertexFormat::Float2) == 2);
    CHECK(vertexFormatComponents(VertexFormat::Float3) == 3);
    CHECK(vertexFormatComponents(VertexFormat::Float4) == 4);

    CHECK(vertexFormatSize(VertexFormat::Float2) == 2 * sizeof(float));
    CHECK(vertexFormatSize(VertexFormat::Float3) == 3 * sizeof(float));
    CHECK(vertexFormatSize(VertexFormat::Float4) == 4 * sizeof(float));
}

TEST_CASE("uniform component counts drive how many values get uploaded") {
    CHECK(uniformComponentCount(UniformType::Float) == 1);
    CHECK(uniformComponentCount(UniformType::Vec2) == 2);
    CHECK(uniformComponentCount(UniformType::Vec3) == 3);
    CHECK(uniformComponentCount(UniformType::Vec4) == 4);
    CHECK(uniformComponentCount(UniformType::Int) == 1);
}

TEST_CASE("PipelineDesc defaults to opaque 3D state") {
    // A default pipeline is the 3D case: depth tested and written, back-face
    // culled, and — the M5 addition — no blending. An overlay pipeline opts into
    // BlendMode::Alpha explicitly, so a stray default can never accidentally
    // blend the scene.
    PipelineDesc desc;
    CHECK(desc.depthTest);
    CHECK(desc.depthWrite);
    CHECK(desc.cullMode == CullMode::Back);
    CHECK(desc.blend == BlendMode::None);
}

TEST_CASE("RenderTargetDesc defaults to a depth-backed RGBA8 target") {
    // The editor viewport wants a sampleable color plus a depth buffer for the
    // 3D pass; those are the defaults so a bare {width,height} desc just works.
    RenderTargetDesc desc;
    CHECK(desc.colorFormat == TextureFormat::RGBA8);
    CHECK(desc.depth);
    CHECK(desc.filter == TextureFilter::Linear);
}

TEST_CASE("resource handle tags are distinct, type-safe, and default-invalid") {
    // The phantom tags make each handle kind its own type at compile time.
    static_assert(!std::is_same_v<BufferHandle, ShaderHandle>);
    static_assert(!std::is_same_v<BufferHandle, PipelineHandle>);
    static_assert(!std::is_same_v<ShaderHandle, PipelineHandle>);
    static_assert(!std::is_same_v<TextureHandle, RenderTargetHandle>);

    CHECK_FALSE(BufferHandle{}.isValid());
    CHECK_FALSE(ShaderHandle::invalid().isValid());
    CHECK_FALSE(RenderTargetHandle{}.isValid());
}
