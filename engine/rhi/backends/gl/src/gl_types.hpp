#pragma once

#include "lumina/rhi/resources.hpp"

#include <glad/gl.h>

#include <cstddef>
#include <cstdint>

// Internal (src-only) header: translates backend-agnostic RHI enums to their GL
// equivalents. Lives under backends/gl/ so it may include a GL header.

namespace lumina::rhi::gl {

inline GLenum toGlTopology(PrimitiveTopology topology) {
    switch (topology) {
    case PrimitiveTopology::Triangles:     return GL_TRIANGLES;
    case PrimitiveTopology::TriangleStrip: return GL_TRIANGLE_STRIP;
    case PrimitiveTopology::Lines:         return GL_LINES;
    case PrimitiveTopology::Points:        return GL_POINTS;
    }
    return GL_TRIANGLES;
}

/// Component count of a vertex format as a GLint (all our formats are GL_FLOAT).
inline GLint toGlComponentCount(VertexFormat format) {
    return static_cast<GLint>(vertexFormatComponents(format));
}

/// Source/destination factors for a blend mode. `None` is handled by the
/// caller disabling GL_BLEND entirely rather than by a factor pair.
struct GlBlendFactors {
    GLenum source;
    GLenum destination;
};

inline GlBlendFactors toGlBlendFactors(BlendMode mode) {
    switch (mode) {
    case BlendMode::Alpha:    return {GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA};
    case BlendMode::Additive: return {GL_SRC_ALPHA, GL_ONE};
    case BlendMode::None:     break;
    }
    return {GL_ONE, GL_ZERO};
}

inline GLenum toGlIndexType(IndexType type) {
    return type == IndexType::UInt16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
}

inline std::size_t indexTypeSize(IndexType type) {
    return type == IndexType::UInt16 ? sizeof(std::uint16_t)
                                     : sizeof(std::uint32_t);
}

/// Sized internal format — how the GPU stores the texture.
inline GLenum toGlInternalFormat(TextureFormat format) {
    switch (format) {
    case TextureFormat::RGBA8: return GL_RGBA8;
    case TextureFormat::RGB8:  return GL_RGB8;
    case TextureFormat::R8:    return GL_R8;
    }
    return GL_RGBA8;
}

/// Client pixel format — how the bytes we hand over are laid out.
inline GLenum toGlPixelFormat(TextureFormat format) {
    switch (format) {
    case TextureFormat::RGBA8: return GL_RGBA;
    case TextureFormat::RGB8:  return GL_RGB;
    case TextureFormat::R8:    return GL_RED;
    }
    return GL_RGBA;
}

inline GLint toGlFilter(TextureFilter filter) {
    return filter == TextureFilter::Nearest ? GL_NEAREST : GL_LINEAR;
}

inline GLint toGlWrap(TextureWrap wrap) {
    switch (wrap) {
    case TextureWrap::Repeat:         return GL_REPEAT;
    case TextureWrap::ClampToEdge:    return GL_CLAMP_TO_EDGE;
    case TextureWrap::MirroredRepeat: return GL_MIRRORED_REPEAT;
    }
    return GL_REPEAT;
}

} // namespace lumina::rhi::gl
