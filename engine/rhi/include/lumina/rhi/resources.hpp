#pragma once

#include "lumina/core/handle.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lumina::rhi {

// Handle aliases for each GPU resource kind. The phantom tag types (declared
// inline here) make BufferHandle/ShaderHandle/PipelineHandle distinct types, so
// the compiler rejects passing one where another is expected — even though all
// three are just {index, generation} at runtime. The backend owns the actual
// GL objects in slot-maps keyed by these handles.
using BufferHandle = core::Handle<struct BufferTag>;
using ShaderHandle = core::Handle<struct ShaderTag>;
using PipelineHandle = core::Handle<struct PipelineTag>;

/// How a buffer's storage is used. Maps to immutable-storage flags in the GL
/// backend: Static = upload once (flags 0); Dynamic = CPU may respecify later
/// (GL_DYNAMIC_STORAGE_BIT).
enum class BufferUsage { Static, Dynamic };

/// A vertex attribute's component type. Float-only for M1; integer/normalized
/// formats get added when a mesh/material actually needs them.
enum class VertexFormat { Float2, Float3, Float4 };

/// Number of float components in a vertex format.
constexpr std::uint32_t vertexFormatComponents(VertexFormat format) {
    switch (format) {
    case VertexFormat::Float2: return 2;
    case VertexFormat::Float3: return 3;
    case VertexFormat::Float4: return 4;
    }
    return 0;
}

/// Size in bytes of a vertex format.
constexpr std::size_t vertexFormatSize(VertexFormat format) {
    return vertexFormatComponents(format) * sizeof(float);
}

/// Primitive assembly mode for a draw.
enum class PrimitiveTopology { Triangles, TriangleStrip, Lines, Points };

/// Describes a GPU buffer to create. `data` (if non-null) provides the initial
/// `size` bytes of contents.
struct BufferDesc {
    std::size_t size = 0;
    const void* data = nullptr;
    BufferUsage usage = BufferUsage::Static;
};

/// One vertex attribute within a vertex buffer's layout.
struct VertexAttribute {
    std::uint32_t location = 0; ///< shader `layout(location=N)`
    VertexFormat format = VertexFormat::Float3;
    std::uint32_t offset = 0; ///< byte offset of this attribute within a vertex
};

/// The layout of one interleaved vertex buffer: the per-vertex byte stride plus
/// the attributes packed into it. This is *format*, owned by the pipeline — it
/// is deliberately separate from the buffer's *bytes*, so one pipeline can be
/// used with many buffers of the same shape (the modern GL "separate format"
/// model).
struct VertexLayout {
    std::uint32_t stride = 0;
    std::vector<VertexAttribute> attributes;
};

/// GLSL sources for a shader program. Inline strings for M1; file loading and
/// hot-reload arrive with the assets layer (M4).
struct ShaderDesc {
    std::string vertexSource;
    std::string fragmentSource;
};

/// Immutable draw-state bundle: which shader, the vertex input layout, and the
/// primitive topology. (Blend/depth/raster state join this when the renderer
/// needs them.)
struct PipelineDesc {
    ShaderHandle shader;
    VertexLayout vertexLayout;
    PrimitiveTopology topology = PrimitiveTopology::Triangles;
};

} // namespace lumina::rhi
