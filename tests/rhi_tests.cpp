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

TEST_CASE("resource handle tags are distinct, type-safe, and default-invalid") {
    // The phantom tags make each handle kind its own type at compile time.
    static_assert(!std::is_same_v<BufferHandle, ShaderHandle>);
    static_assert(!std::is_same_v<BufferHandle, PipelineHandle>);
    static_assert(!std::is_same_v<ShaderHandle, PipelineHandle>);

    CHECK_FALSE(BufferHandle{}.isValid());
    CHECK_FALSE(ShaderHandle::invalid().isValid());
}
