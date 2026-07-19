#include "lumina/rhi/device.hpp"

#include "lumina/core/assert.hpp"
#include "lumina/core/log.hpp"
#include "lumina/platform/window.hpp"

// The ONE place (with its sibling gl_debug_ui.cpp) allowed to include GL.
#include <glad/gl.h>

namespace lumina::rhi {

namespace {

/// Map a GL debug message severity to one of our log levels.
core::LogLevel severityToLevel(GLenum severity) {
    switch (severity) {
    case GL_DEBUG_SEVERITY_HIGH:   return core::LogLevel::Error;
    case GL_DEBUG_SEVERITY_MEDIUM: return core::LogLevel::Warn;
    case GL_DEBUG_SEVERITY_LOW:    return core::LogLevel::Info;
    default:                       return core::LogLevel::Trace; // NOTIFICATION
    }
}

/// Routes GL's own error/perf messages into our logger. Registered via
/// glDebugMessageCallback; fires synchronously (GL_DEBUG_OUTPUT_SYNCHRONOUS) so
/// a breakpoint here lands on the exact offending GL call. GLAD_API_PTR is the
/// calling convention glad uses for GLDEBUGPROC (a no-op on Linux, __stdcall on
/// Windows) — matching it keeps the signature assignable to the callback type.
void GLAD_API_PTR glDebugCallback(GLenum /*source*/, GLenum type, GLuint id,
                                  GLenum severity, GLsizei /*length*/,
                                  const GLchar* message, const void* /*user*/) {
    core::logFormatted(severityToLevel(severity), "[GL] ({}) type=0x{:x} {}",
                       id, static_cast<unsigned>(type), message);
}

/// Concrete OpenGL 4.5 device. Holds the window to load GL, size the viewport,
/// and present. Immediate-style for M0 — no command buffers yet.
class GlDevice final : public IDevice {
public:
    explicit GlDevice(platform::IWindow& window) : window_(window) {
        // Load GL entry points through the platform's loader — this is the seam
        // that lets us use glad without the RHI ever including a GLFW header.
        const int version = gladLoadGL(
            reinterpret_cast<GLADloadfunc>(window_.glProcLoader()));
        LUM_VERIFY(version != 0, "gladLoadGL failed to load OpenGL 4.5");

        LUM_LOG_INFO("OpenGL {}.{} — {} / {}", GLAD_VERSION_MAJOR(version),
                     GLAD_VERSION_MINOR(version),
                     reinterpret_cast<const char*>(glGetString(GL_RENDERER)),
                     reinterpret_cast<const char*>(glGetString(GL_VERSION)));

        installDebugCallback();
    }

    void beginFrame() override {
        // Default framebuffer; viewport tracks the (possibly resized) window.
        const auto size = window_.framebufferSize();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, size.width, size.height);
    }

    void clear(const Rgba& color) override {
        glClearColor(color.r, color.g, color.b, color.a);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    void present() override { window_.swapBuffers(); }

private:
    void installDebugCallback() {
        // Only present if we got a debug context (we request one in the window
        // hints). GL_KHR_debug / 4.3+ guarantees the entry points at 4.5.
        GLint flags = 0;
        glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
        if ((flags & GL_CONTEXT_FLAG_DEBUG_BIT) == 0) {
            LUM_LOG_WARN("no GL debug context; skipping debug callback");
            return;
        }
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(glDebugCallback, nullptr);
        // Enable everything...
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0,
                              nullptr, GL_TRUE);
        // ...then silence NOTIFICATION severity. On NVIDIA this fires once per
        // buffer upload (e.g. ImGui streams vertex data every frame), which
        // floods the log with no diagnostic value. Errors/warnings/perf stay on.
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE,
                              GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr,
                              GL_FALSE);
        LUM_LOG_INFO("GL debug callback installed");
    }

    platform::IWindow& window_;
};

} // namespace

std::unique_ptr<IDevice> createGlDevice(platform::IWindow& window) {
    return std::make_unique<GlDevice>(window);
}

} // namespace lumina::rhi
