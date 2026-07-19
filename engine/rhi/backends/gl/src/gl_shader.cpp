#include "gl_shader.hpp"

#include "lumina/core/log.hpp"

namespace lumina::rhi::gl {

namespace {

/// Fetch a shader's info log as a trimmed std::string.
std::string shaderInfoLog(GLuint shader) {
    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    std::string log(static_cast<std::size_t>(length), '\0');
    glGetShaderInfoLog(shader, length, nullptr, log.data());
    if (!log.empty() && log.back() == '\0') {
        log.pop_back(); // GL counts the null terminator in the length
    }
    return log;
}

std::string programInfoLog(GLuint program) {
    GLint length = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    std::string log(static_cast<std::size_t>(length), '\0');
    glGetProgramInfoLog(program, length, nullptr, log.data());
    if (!log.empty() && log.back() == '\0') {
        log.pop_back();
    }
    return log;
}

/// Compile one shader stage. Returns 0 on failure (log emitted).
GLuint compileStage(GLenum stage, const std::string& source, const char* label) {
    const GLuint shader = glCreateShader(stage);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        LUM_LOG_ERROR("{} shader compile failed:\n{}", label, shaderInfoLog(shader));
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

} // namespace

GLuint compileProgram(const std::string& vertexSource,
                      const std::string& fragmentSource) {
    const GLuint vs = compileStage(GL_VERTEX_SHADER, vertexSource, "vertex");
    if (vs == 0) {
        return 0;
    }
    const GLuint fs = compileStage(GL_FRAGMENT_SHADER, fragmentSource, "fragment");
    if (fs == 0) {
        glDeleteShader(vs);
        return 0;
    }

    const GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    // The stage objects are no longer needed once linked into the program.
    glDetachShader(program, vs);
    glDetachShader(program, fs);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        LUM_LOG_ERROR("shader link failed:\n{}", programInfoLog(program));
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

} // namespace lumina::rhi::gl
