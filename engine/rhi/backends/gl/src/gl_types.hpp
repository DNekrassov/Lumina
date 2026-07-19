#pragma once

#include "lumina/rhi/resources.hpp"

#include <glad/gl.h>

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

} // namespace lumina::rhi::gl
