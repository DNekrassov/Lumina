#pragma once

#include <glad/gl.h>

#include <string>

// Internal (src-only) helper: GLSL compile + link. Kept out of gl_device.cpp so
// the device file stays focused on resource/draw plumbing.

namespace lumina::rhi::gl {

/// Compile a vertex + fragment program from GLSL source. Returns the linked GL
/// program name, or 0 on any compile/link failure (the info log is emitted via
/// core::Log). The caller owns the returned program (glDeleteProgram).
///
/// `outLog` (if non-null) receives the compile/link info log — empty on a clean
/// build, the diagnostics otherwise — so an in-engine editor can surface errors
/// inline rather than only in the console.
GLuint compileProgram(const std::string& vertexSource,
                      const std::string& fragmentSource,
                      std::string* outLog = nullptr);

} // namespace lumina::rhi::gl
