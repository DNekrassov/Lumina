#include "lumina/rhi/device.hpp"

#include "lumina/core/assert.hpp"
#include "lumina/core/log.hpp"
#include "lumina/core/slot_map.hpp"
#include "lumina/platform/window.hpp"

#include "gl_shader.hpp"
#include "gl_types.hpp"

// The ONE place (with its sibling gl_debug_ui.cpp) allowed to include GL.
#include <glad/gl.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace lumina::rhi {

namespace {

// --- backend-side resource records ------------------------------------------
// Stored in slot-maps keyed by handles; these hold the concrete GL names.
struct GlBuffer {
    GLuint id = 0;
    GLsizeiptr size = 0;
};
struct GlProgram {
    GLuint program = 0;
};
struct GlTexture {
    GLuint id = 0;
    int width = 0;
    int height = 0;
};
struct GlRenderTarget {
    GLuint fbo = 0;
    GLuint depthRbo = 0;   ///< 0 when the target has no depth attachment
    TextureHandle color;   ///< the sampleable color attachment (lives in textures_)
    int width = 0;
    int height = 0;
    // Kept so a resize can rebuild the attachments with the same properties.
    TextureFormat colorFormat = TextureFormat::RGBA8;
    bool depth = true;
    TextureFilter filter = TextureFilter::Linear;
};
struct GlPipeline {
    GLuint vao = 0;
    GLuint program = 0;
    GLenum topology = GL_TRIANGLES;
    GLsizei stride = 0;
    bool depthTest = true;
    bool depthWrite = true;
    CullMode cullMode = CullMode::Back;
    BlendMode blend = BlendMode::None;
};

/// Reinterpret a handle from one phantom tag to another. Handle<T> is just
/// {index, generation} regardless of T, so this bridges the public RHI tags
/// (BufferTag/…) and the backend's slot-map tags (GlBuffer/…) with no runtime
/// cost. Confined to the backend — the public API only ever sees the RHI tags.
template <class ToTag, class FromTag>
core::Handle<ToTag> handleCast(core::Handle<FromTag> h) {
    return core::Handle<ToTag>{h.index, h.generation};
}

/// Map a GL uniform type to the RHI's editable value types. Returns false for
/// samplers, matrices, bools and anything else that is not a material value
/// parameter — those are excluded from reflection.
bool glTypeToUniformType(GLenum glType, UniformType& out) {
    switch (glType) {
    case GL_FLOAT:      out = UniformType::Float; return true;
    case GL_FLOAT_VEC2: out = UniformType::Vec2;  return true;
    case GL_FLOAT_VEC3: out = UniformType::Vec3;  return true;
    case GL_FLOAT_VEC4: out = UniformType::Vec4;  return true;
    case GL_INT:        out = UniformType::Int;   return true;
    default:            return false;
    }
}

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
/// and present, plus slot-maps owning the created GPU resources. Immediate-
/// style for M1 — no command buffers yet.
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

    ~GlDevice() override {
        // Sweep any resources the caller didn't explicitly destroy, so no GPU
        // object outlives the device. This is the slot-map's forEach in action.
        // Render targets first: their color textures are swept with textures_.
        renderTargets_.forEach([](GlRenderTarget& rt) {
            if (rt.fbo != 0) glDeleteFramebuffers(1, &rt.fbo);
            if (rt.depthRbo != 0) glDeleteRenderbuffers(1, &rt.depthRbo);
        });
        pipelines_.forEach([](GlPipeline& p) { glDeleteVertexArrays(1, &p.vao); });
        programs_.forEach([](GlProgram& p) { glDeleteProgram(p.program); });
        buffers_.forEach([](GlBuffer& b) { glDeleteBuffers(1, &b.id); });
        textures_.forEach([](GlTexture& t) { glDeleteTextures(1, &t.id); });
    }

    // --- frame ops ----------------------------------------------------------
    void beginFrame() override {
        const auto size = window_.framebufferSize();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, size.width, size.height);
    }

    void clear(const Rgba& color) override {
        glClearColor(color.r, color.g, color.b, color.a);
        // glClear(GL_DEPTH_BUFFER_BIT) is gated by the depth write mask: if the
        // last pipeline bound (e.g. the overlay pass) left glDepthMask(GL_FALSE),
        // the depth buffer would not actually clear and would retain stale values
        // across frames. Force the mask on for the clear, then leave it on — the
        // next bindPipeline sets the mask it wants anyway.
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    void present() override { window_.swapBuffers(); }

    Extent2D framebufferSize() const override {
        const auto size = window_.framebufferSize();
        return Extent2D{size.width, size.height};
    }

    void beginRenderPass(RenderTargetHandle handle) override {
        const GlRenderTarget* rt =
            renderTargets_.get(handleCast<GlRenderTarget>(handle));
        if (rt == nullptr) {
            LUM_LOG_ERROR("beginRenderPass: invalid/stale render target");
            return;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, rt->fbo);
        glViewport(0, 0, rt->width, rt->height);
    }

    void endRenderPass() override {
        // Back to the window: same state beginFrame establishes.
        const auto size = window_.framebufferSize();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, size.width, size.height);
    }

    // --- resource creation --------------------------------------------------
    BufferHandle createBuffer(const BufferDesc& desc) override {
        GLuint id = 0;
        glCreateBuffers(1, &id);
        const GLbitfield flags =
            (desc.usage == BufferUsage::Dynamic) ? GL_DYNAMIC_STORAGE_BIT : 0;
        // Immutable storage (4.5): size is fixed; contents come from desc.data
        // (may be null to allocate uninitialised — only useful for Dynamic).
        glNamedBufferStorage(id, static_cast<GLsizeiptr>(desc.size), desc.data,
                             flags);
        const auto h = buffers_.insert(
            GlBuffer{id, static_cast<GLsizeiptr>(desc.size)});
        return handleCast<BufferTag>(h);
    }

    TextureHandle createTexture(const TextureDesc& desc) override {
        GLuint id = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &id);

        // Immutable storage: dimensions/format fixed for the texture's life
        // (1 mip level for now — mipmaps arrive with real assets in M3).
        glTextureStorage2D(id, 1, gl::toGlInternalFormat(desc.format),
                           desc.width, desc.height);

        if (desc.data != nullptr) {
            glTextureSubImage2D(id, 0, 0, 0, desc.width, desc.height,
                                gl::toGlPixelFormat(desc.format),
                                GL_UNSIGNED_BYTE, desc.data);
        }

        const GLint filter = gl::toGlFilter(desc.filter);
        const GLint wrap = gl::toGlWrap(desc.wrap);
        glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, filter);
        glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, filter);
        glTextureParameteri(id, GL_TEXTURE_WRAP_S, wrap);
        glTextureParameteri(id, GL_TEXTURE_WRAP_T, wrap);

        const auto h = textures_.insert(GlTexture{id, desc.width, desc.height});
        return handleCast<TextureTag>(h);
    }

    RenderTargetHandle createRenderTarget(const RenderTargetDesc& desc) override {
        GlRenderTarget rt;
        rt.colorFormat = desc.colorFormat;
        rt.depth = desc.depth;
        rt.filter = desc.filter;
        if (!buildRenderTarget(rt, desc.width, desc.height)) {
            return RenderTargetHandle::invalid(); // incomplete FBO; log emitted
        }
        return handleCast<RenderTargetTag>(renderTargets_.insert(rt));
    }

    void updateBuffer(BufferHandle handle, const void* data, std::size_t size,
                      std::size_t offset) override {
        const GlBuffer* b = buffers_.get(handleCast<GlBuffer>(handle));
        if (b == nullptr) {
            LUM_LOG_ERROR("updateBuffer: invalid/stale buffer handle");
            return;
        }
        // Requires the buffer to have been created with BufferUsage::Dynamic,
        // otherwise its immutable storage has no GL_DYNAMIC_STORAGE_BIT.
        glNamedBufferSubData(b->id, static_cast<GLintptr>(offset),
                             static_cast<GLsizeiptr>(size), data);
    }

    void resizeRenderTarget(RenderTargetHandle handle, int width,
                            int height) override {
        GlRenderTarget* rt = renderTargets_.get(handleCast<GlRenderTarget>(handle));
        if (rt == nullptr) {
            LUM_LOG_ERROR("resizeRenderTarget: invalid/stale handle");
            return;
        }
        if (rt->width == width && rt->height == height) {
            return; // unchanged — avoid churning GL objects every frame
        }
        releaseRenderTargetGl(*rt);
        buildRenderTarget(*rt, width, height); // reuses the stored format/depth
    }

    TextureHandle renderTargetColor(RenderTargetHandle handle) const override {
        const GlRenderTarget* rt =
            renderTargets_.get(handleCast<GlRenderTarget>(handle));
        return rt ? rt->color : TextureHandle::invalid();
    }

    std::uint64_t nativeTextureId(TextureHandle handle) const override {
        const GlTexture* t = textures_.get(handleCast<GlTexture>(handle));
        return t ? static_cast<std::uint64_t>(t->id) : 0;
    }

    ShaderHandle createShader(const ShaderDesc& desc) override {
        const GLuint program = gl::compileProgram(
            desc.vertexSource, desc.fragmentSource, &lastCompileLog_);
        if (program == 0) {
            return ShaderHandle::invalid(); // compile/link failed; log captured
        }
        return handleCast<ShaderTag>(programs_.insert(GlProgram{program}));
    }

    PipelineHandle createPipeline(const PipelineDesc& desc) override {
        const GlProgram* prog = programs_.get(handleCast<GlProgram>(desc.shader));
        if (prog == nullptr) {
            LUM_LOG_ERROR("createPipeline: invalid/stale shader handle");
            return PipelineHandle::invalid();
        }

        // Build a VAO that encodes the vertex FORMAT only (no buffer bound yet).
        // Attributes reference binding slot 0; the buffer is attached at draw
        // time via glVertexArrayVertexBuffer — this is the modern GL separation
        // of format (pipeline) from data (buffer).
        GLuint vao = 0;
        glCreateVertexArrays(1, &vao);
        for (const VertexAttribute& attr : desc.vertexLayout.attributes) {
            glEnableVertexArrayAttrib(vao, attr.location);
            glVertexArrayAttribFormat(vao, attr.location,
                                      gl::toGlComponentCount(attr.format),
                                      GL_FLOAT, GL_FALSE, attr.offset);
            glVertexArrayAttribBinding(vao, attr.location, /*binding*/ 0);
        }

        const auto h = pipelines_.insert(
            GlPipeline{vao, prog->program, gl::toGlTopology(desc.topology),
                       static_cast<GLsizei>(desc.vertexLayout.stride),
                       desc.depthTest, desc.depthWrite, desc.cullMode,
                       desc.blend});
        return handleCast<PipelineTag>(h);
    }

    void destroyBuffer(BufferHandle handle) override {
        const auto h = handleCast<GlBuffer>(handle);
        if (GlBuffer* b = buffers_.get(h)) {
            glDeleteBuffers(1, &b->id);
            buffers_.erase(h);
        }
    }
    void destroyShader(ShaderHandle handle) override {
        const auto h = handleCast<GlProgram>(handle);
        if (GlProgram* p = programs_.get(h)) {
            glDeleteProgram(p->program);
            programs_.erase(h);
        }
    }
    void destroyPipeline(PipelineHandle handle) override {
        const auto h = handleCast<GlPipeline>(handle);
        if (GlPipeline* p = pipelines_.get(h)) {
            glDeleteVertexArrays(1, &p->vao);
            pipelines_.erase(h);
        }
    }
    void destroyTexture(TextureHandle handle) override {
        const auto h = handleCast<GlTexture>(handle);
        if (GlTexture* t = textures_.get(h)) {
            glDeleteTextures(1, &t->id);
            textures_.erase(h);
        }
    }
    void destroyRenderTarget(RenderTargetHandle handle) override {
        const auto h = handleCast<GlRenderTarget>(handle);
        if (GlRenderTarget* rt = renderTargets_.get(h)) {
            releaseRenderTargetGl(*rt); // fbo + depth rbo + color texture
            renderTargets_.erase(h);
        }
    }

    // --- immediate-mode draw ------------------------------------------------
    void bindPipeline(PipelineHandle handle) override {
        const GlPipeline* p = pipelines_.get(handleCast<GlPipeline>(handle));
        if (p == nullptr) {
            LUM_LOG_ERROR("bindPipeline: invalid/stale pipeline handle");
            return;
        }
        glUseProgram(p->program);
        glBindVertexArray(p->vao);
        currentVao_ = p->vao;
        currentStride_ = p->stride;
        currentTopology_ = p->topology;

        // Fixed-function state travels with the pipeline, so binding one fully
        // determines how its draws behave — no leftover state from a previous
        // pipeline (or from ImGui's overlay pass) can leak in.
        if (p->depthTest) {
            glEnable(GL_DEPTH_TEST);
        } else {
            glDisable(GL_DEPTH_TEST);
        }
        glDepthMask(p->depthWrite ? GL_TRUE : GL_FALSE);

        if (p->cullMode == CullMode::None) {
            glDisable(GL_CULL_FACE);
        } else {
            glEnable(GL_CULL_FACE);
            glCullFace(p->cullMode == CullMode::Back ? GL_BACK : GL_FRONT);
        }

        if (p->blend == BlendMode::None) {
            glDisable(GL_BLEND);
        } else {
            glEnable(GL_BLEND);
            const auto factors = gl::toGlBlendFactors(p->blend);
            glBlendFunc(factors.source, factors.destination);
        }
    }

    void bindVertexBuffer(BufferHandle handle, std::uint32_t binding) override {
        const GlBuffer* b = buffers_.get(handleCast<GlBuffer>(handle));
        if (b == nullptr) {
            LUM_LOG_ERROR("bindVertexBuffer: invalid/stale buffer handle");
            return;
        }
        LUM_ASSERT(currentVao_ != 0,
                   "bindVertexBuffer called before bindPipeline");
        // Attach the buffer to the current VAO's binding slot with the
        // pipeline's stride. Offset 0: attributes carry their own offsets.
        glVertexArrayVertexBuffer(currentVao_, binding, b->id, 0, currentStride_);
    }

    void bindIndexBuffer(BufferHandle handle, IndexType type) override {
        const GlBuffer* b = buffers_.get(handleCast<GlBuffer>(handle));
        if (b == nullptr) {
            LUM_LOG_ERROR("bindIndexBuffer: invalid/stale buffer handle");
            return;
        }
        LUM_ASSERT(currentVao_ != 0,
                   "bindIndexBuffer called before bindPipeline");
        // The element buffer is VAO state, so it attaches to the current VAO.
        glVertexArrayElementBuffer(currentVao_, b->id);
        currentIndexType_ = gl::toGlIndexType(type);
        currentIndexSize_ = gl::indexTypeSize(type);
    }

    void bindUniformBuffer(BufferHandle handle, std::uint32_t slot) override {
        const GlBuffer* b = buffers_.get(handleCast<GlBuffer>(handle));
        if (b == nullptr) {
            LUM_LOG_ERROR("bindUniformBuffer: invalid/stale buffer handle");
            return;
        }
        glBindBufferBase(GL_UNIFORM_BUFFER, slot, b->id);
    }

    void bindTexture(TextureHandle handle, std::uint32_t slot) override {
        const GlTexture* t = textures_.get(handleCast<GlTexture>(handle));
        if (t == nullptr) {
            LUM_LOG_ERROR("bindTexture: invalid/stale texture handle");
            return;
        }
        glBindTextureUnit(slot, t->id);
    }

    std::vector<UniformInfo> reflectUniforms(ShaderHandle handle) override {
        std::vector<UniformInfo> out;
        const GlProgram* prog = programs_.get(handleCast<GlProgram>(handle));
        if (prog == nullptr) {
            LUM_LOG_ERROR("reflectUniforms: invalid/stale shader handle");
            return out;
        }

        GLint count = 0;
        glGetProgramiv(prog->program, GL_ACTIVE_UNIFORMS, &count);
        GLint maxNameLen = 0;
        glGetProgramiv(prog->program, GL_ACTIVE_UNIFORM_MAX_LENGTH, &maxNameLen);
        std::string nameBuf(static_cast<std::size_t>(std::max(maxNameLen, 1)),
                            '\0');

        for (GLint i = 0; i < count; ++i) {
            GLsizei len = 0;
            GLint size = 0;
            GLenum glType = 0;
            glGetActiveUniform(prog->program, static_cast<GLuint>(i), maxNameLen,
                               &len, &size, &glType, nameBuf.data());
            std::string name(nameBuf.data(), static_cast<std::size_t>(len));
            // An array uniform is reported as "uFoo[0]"; key it by the base name.
            if (const auto b = name.find('['); b != std::string::npos) {
                name.resize(b);
            }

            UniformType type;
            if (!glTypeToUniformType(glType, type)) {
                continue; // sampler / matrix / bool — not an editable value param
            }
            const GLint loc = glGetUniformLocation(prog->program, name.c_str());
            if (loc < 0) {
                continue; // location -1 => backed by a UBO block (engine-managed)
            }
            out.push_back(UniformInfo{std::move(name), type, loc});
        }
        return out;
    }

    void setUniform(int location, UniformType type, const void* data) override {
        // Operates on the program made current by the last bindPipeline.
        const auto* f = static_cast<const float*>(data);
        switch (type) {
        case UniformType::Float: glUniform1f(location, f[0]); break;
        case UniformType::Vec2:  glUniform2fv(location, 1, f); break;
        case UniformType::Vec3:  glUniform3fv(location, 1, f); break;
        case UniformType::Vec4:  glUniform4fv(location, 1, f); break;
        case UniformType::Int:
            glUniform1i(location, *static_cast<const int*>(data));
            break;
        }
    }

    std::string lastShaderCompileLog() const override { return lastCompileLog_; }

    void draw(std::uint32_t vertexCount, std::uint32_t firstVertex) override {
        glDrawArrays(currentTopology_, static_cast<GLint>(firstVertex),
                     static_cast<GLsizei>(vertexCount));
    }

    void drawIndexed(std::uint32_t indexCount,
                     std::uint32_t firstIndex) override {
        // The last argument is a BYTE OFFSET into the element buffer, not an
        // index count — hence the multiply by the index width.
        const auto byteOffset =
            static_cast<std::uintptr_t>(firstIndex) * currentIndexSize_;
        glDrawElements(currentTopology_, static_cast<GLsizei>(indexCount),
                       currentIndexType_,
                       reinterpret_cast<const void*>(byteOffset));
    }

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

    /// (Re)create `rt`'s GL objects at `width`x`height` using its stored format,
    /// depth flag and filter. Returns false (and cleans up) if the resulting FBO
    /// is not complete. Shared by createRenderTarget and resizeRenderTarget.
    bool buildRenderTarget(GlRenderTarget& rt, int width, int height) {
        rt.width = width;
        rt.height = height;

        // Color is an ordinary sampleable texture (created via the normal path so
        // it lives in textures_ and works with bindTexture / nativeTextureId).
        // ClampToEdge so sampling the panel's edge does not wrap the far side in.
        TextureDesc cd;
        cd.width = width;
        cd.height = height;
        cd.format = rt.colorFormat;
        cd.filter = rt.filter;
        cd.wrap = TextureWrap::ClampToEdge;
        rt.color = createTexture(cd);
        const GlTexture* colorTex =
            textures_.get(handleCast<GlTexture>(rt.color));

        glCreateFramebuffers(1, &rt.fbo);
        glNamedFramebufferTexture(rt.fbo, GL_COLOR_ATTACHMENT0, colorTex->id, 0);

        if (rt.depth) {
            // A renderbuffer, not a texture: depth is written for the depth test
            // but nothing samples it (picking is CPU-side), so this is cheaper.
            glCreateRenderbuffers(1, &rt.depthRbo);
            glNamedRenderbufferStorage(rt.depthRbo, GL_DEPTH_COMPONENT24, width,
                                       height);
            glNamedFramebufferRenderbuffer(rt.fbo, GL_DEPTH_ATTACHMENT,
                                           GL_RENDERBUFFER, rt.depthRbo);
        }

        const GLenum status =
            glCheckNamedFramebufferStatus(rt.fbo, GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            LUM_LOG_ERROR("render target incomplete (0x{:x}) at {}x{}",
                          static_cast<unsigned>(status), width, height);
            releaseRenderTargetGl(rt);
            return false;
        }
        return true;
    }

    /// Delete a render target's GL objects (fbo, depth renderbuffer) and its
    /// color texture, leaving the record zeroed so it can be rebuilt or erased.
    void releaseRenderTargetGl(GlRenderTarget& rt) {
        if (rt.fbo != 0) {
            glDeleteFramebuffers(1, &rt.fbo);
            rt.fbo = 0;
        }
        if (rt.depthRbo != 0) {
            glDeleteRenderbuffers(1, &rt.depthRbo);
            rt.depthRbo = 0;
        }
        if (rt.color.isValid()) {
            destroyTexture(rt.color);
            rt.color = TextureHandle::invalid();
        }
    }

    platform::IWindow& window_;

    core::SlotMap<GlBuffer> buffers_;
    core::SlotMap<GlProgram> programs_;
    core::SlotMap<GlPipeline> pipelines_;
    core::SlotMap<GlTexture> textures_;
    core::SlotMap<GlRenderTarget> renderTargets_;

    /// Info log from the most recent createShader, for an editor to display.
    std::string lastCompileLog_;

    // Current bound-pipeline state for immediate-mode draws.
    GLuint currentVao_ = 0;
    GLsizei currentStride_ = 0;
    GLenum currentTopology_ = GL_TRIANGLES;
    GLenum currentIndexType_ = GL_UNSIGNED_INT;
    std::size_t currentIndexSize_ = sizeof(std::uint32_t);
};

} // namespace

std::unique_ptr<IDevice> createGlDevice(platform::IWindow& window) {
    return std::make_unique<GlDevice>(window);
}

} // namespace lumina::rhi
