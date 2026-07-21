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
using TextureHandle = core::Handle<struct TextureTag>;
using RenderTargetHandle = core::Handle<struct RenderTargetTag>;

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

/// Scalar/vector types a shader uniform can be reflected as and set to. Only the
/// value types a material parameter uses — samplers and matrices are handled by
/// the engine's own binds, not exposed as editable material params.
enum class UniformType { Float, Vec2, Vec3, Vec4, Int };

/// Number of 4-byte components a UniformType occupies (Int counts as 1).
constexpr std::uint32_t uniformComponentCount(UniformType type) {
    switch (type) {
    case UniformType::Float: return 1;
    case UniformType::Vec2:  return 2;
    case UniformType::Vec3:  return 3;
    case UniformType::Vec4:  return 4;
    case UniformType::Int:   return 1;
    }
    return 0;
}

/// One reflected shader uniform: its GLSL name, value type, and the location to
/// set it at. Returned by IDevice::reflectUniforms so a material inspector can
/// auto-generate a widget per parameter and the renderer can upload by location.
struct UniformInfo {
    std::string name;
    UniformType type = UniformType::Float;
    int location = -1;
};

/// Size in bytes of a vertex format.
constexpr std::size_t vertexFormatSize(VertexFormat format) {
    return vertexFormatComponents(format) * sizeof(float);
}

/// Primitive assembly mode for a draw.
enum class PrimitiveTopology { Triangles, TriangleStrip, Lines, Points };

/// Width of the values in an index buffer. UInt16 halves index bandwidth and is
/// plenty for meshes under 65536 vertices.
enum class IndexType { UInt16, UInt32 };

/// Which triangle facing gets discarded before rasterization. Back-face culling
/// roughly halves fragment work on closed geometry like a cube.
enum class CullMode { None, Back, Front };

/// How a fragment's color combines with what is already in the framebuffer.
///
/// Opaque 3D geometry wants None — the depth test decides what is visible and
/// blending would only cost bandwidth. A 2D overlay needs Alpha: sprites have
/// transparent regions and antialiased glyph edges are *entirely* partial
/// coverage, so without it text renders as hard-edged blocks on opaque quads.
enum class BlendMode {
    None,     ///< src replaces dst
    Alpha,    ///< src*srcA + dst*(1-srcA) — standard transparency
    Additive, ///< src*srcA + dst — glows, particles
};

/// Pixel layout of a texture's data.
enum class TextureFormat { RGBA8, RGB8, R8 };

/// Sampling filter used when a texel does not map 1:1 to a pixel.
/// Nearest gives crisp blocks (good for a checkerboard), Linear smooths.
enum class TextureFilter { Nearest, Linear };

/// Behaviour for texture coordinates outside [0, 1].
enum class TextureWrap { Repeat, ClampToEdge, MirroredRepeat };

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

/// Describes a 2D texture. `data` (if non-null) supplies width*height texels in
/// `format`; pass null to allocate storage without uploading yet.
struct TextureDesc {
    int width = 0;
    int height = 0;
    TextureFormat format = TextureFormat::RGBA8;
    const void* data = nullptr;
    TextureFilter filter = TextureFilter::Linear;
    TextureWrap wrap = TextureWrap::Repeat;
};

/// Describes an offscreen render target: an FBO with a SAMPLEABLE color texture
/// and an optional depth attachment. Rendering into one instead of the window
/// is what lets a result be fed back as a texture — an editor viewport panel, or
/// later a shadow map / post-process input.
///
/// The depth attachment is a renderbuffer (write-only, cheaper) rather than a
/// texture, because nothing yet SAMPLES scene depth — picking is done CPU-side.
/// When a pass needs to read depth (shadows), this grows a `depthSampleable`
/// flag; until then, purpose-built means a renderbuffer.
struct RenderTargetDesc {
    int width = 0;
    int height = 0;
    TextureFormat colorFormat = TextureFormat::RGBA8;
    bool depth = true; ///< attach a depth renderbuffer for depth-tested 3D
    TextureFilter filter = TextureFilter::Linear; ///< how the color is sampled
};

/// Immutable draw-state bundle: which shader, the vertex input layout, the
/// primitive topology, and the fixed-function state applied when it is bound.
///
/// Depth testing is what makes 3D geometry occlude correctly — without it,
/// triangles simply paint in submission order and a cube's back faces can cover
/// its front ones.
struct PipelineDesc {
    ShaderHandle shader;
    VertexLayout vertexLayout;
    PrimitiveTopology topology = PrimitiveTopology::Triangles;

    bool depthTest = true;  ///< reject fragments behind what's already drawn
    bool depthWrite = true; ///< record this fragment's depth for later tests
    CullMode cullMode = CullMode::Back;
    BlendMode blend = BlendMode::None;
};

} // namespace lumina::rhi
