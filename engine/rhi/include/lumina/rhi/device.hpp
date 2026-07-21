#pragma once

#include "lumina/rhi/resources.hpp"
#include "lumina/rhi/types.hpp"

#include <cstdint>
#include <memory>

namespace lumina::platform {
class IWindow;
}

namespace lumina::rhi {

/// The render device: the backend-agnostic entry point to the GPU.
///
/// M0 keeps this deliberately tiny — begin a frame, clear, present. This is the
/// "keep the RHI thin" invariant in action: resource creation (buffers,
/// textures, shaders, pipelines) and a command context arrive in M1+ when there
/// is actually a triangle to draw. Growing the interface before a second
/// backend or a real draw path exists would be speculative abstraction.
///
/// Above this interface, NOTHING includes a GL header. The only implementation
/// today is the GL backend (createGlDevice), but callers see only IDevice.
class IDevice {
public:
    virtual ~IDevice() = default;

    /// Start a frame: bind the default framebuffer and set the viewport to the
    /// window's current framebuffer size (handles resize/HiDPI).
    virtual void beginFrame() = 0;

    /// Clear the bound framebuffer's color (and depth) to `color`.
    virtual void clear(const Rgba& color) = 0;

    /// Present the completed frame (swaps the window's buffers).
    virtual void present() = 0;

    /// Current framebuffer size in pixels. Exposed here so render code (e.g. a
    /// layer computing a projection aspect ratio) can size itself without the
    /// window being leaked above the RHI.
    virtual Extent2D framebufferSize() const = 0;

    /// Direct all subsequent draws into `handle`'s offscreen framebuffer, with
    /// the viewport set to its size. `clear()` and draws then affect that target
    /// instead of the window. Pair with endRenderPass().
    virtual void beginRenderPass(RenderTargetHandle handle) = 0;

    /// End the current offscreen pass: rebind the window's default framebuffer
    /// and restore the window-sized viewport (as beginFrame would).
    virtual void endRenderPass() = 0;

    // --- Resource creation: descriptors in, handles out ---------------------
    // The returned handle indexes a backend-owned slot-map. An invalid handle
    // means creation failed (e.g. a shader that would not compile) — the info
    // log is emitted via core::Log so failures are loud.

    virtual BufferHandle createBuffer(const BufferDesc& desc) = 0;
    virtual ShaderHandle createShader(const ShaderDesc& desc) = 0;
    virtual PipelineHandle createPipeline(const PipelineDesc& desc) = 0;
    virtual TextureHandle createTexture(const TextureDesc& desc) = 0;
    virtual RenderTargetHandle
    createRenderTarget(const RenderTargetDesc& desc) = 0;

    virtual void destroyBuffer(BufferHandle handle) = 0;
    virtual void destroyShader(ShaderHandle handle) = 0;
    virtual void destroyPipeline(PipelineHandle handle) = 0;
    virtual void destroyTexture(TextureHandle handle) = 0;
    virtual void destroyRenderTarget(RenderTargetHandle handle) = 0;

    /// Respecify part of a buffer's contents. Requires BufferUsage::Dynamic.
    /// Used every frame to push updated uniforms (e.g. the view-projection).
    virtual void updateBuffer(BufferHandle handle, const void* data,
                              std::size_t size, std::size_t offset = 0) = 0;

    /// Resize a render target's attachments in place, keeping the handle valid.
    /// A no-op if the size is unchanged. Used when an editor viewport panel is
    /// dragged to a new size.
    virtual void resizeRenderTarget(RenderTargetHandle handle, int width,
                                    int height) = 0;

    /// The sampleable color texture of a render target — bind or display it like
    /// any other texture once the pass that filled it has ended.
    virtual TextureHandle
    renderTargetColor(RenderTargetHandle handle) const = 0;

    /// The backend's native texture name (the GL texture id) as a plain integer.
    /// The ONE deliberate escape hatch out of the handle abstraction: Dear ImGui
    /// needs a raw texture id for ImGui::Image, and returning an integer (not a
    /// GL type) lets the editor display a render target without any code above
    /// the RHI including a GL header. Returns 0 for an invalid handle.
    virtual std::uint64_t nativeTextureId(TextureHandle handle) const = 0;

    // --- Immediate-mode draw ------------------------------------------------
    // Thin bind/draw primitives. Sorting/batching is a renderer-layer concern
    // (the RenderQueue, M3) built on top of these, not baked in here.

    /// Bind a pipeline: its shader program + vertex format become current.
    virtual void bindPipeline(PipelineHandle handle) = 0;

    /// Bind a vertex buffer to a layout binding slot of the current pipeline.
    virtual void bindVertexBuffer(BufferHandle handle,
                                  std::uint32_t binding = 0) = 0;

    /// Bind an index buffer for subsequent drawIndexed calls.
    virtual void bindIndexBuffer(BufferHandle handle, IndexType type) = 0;

    /// Bind a buffer as a uniform block at `slot`, matching the shader's
    /// `layout(std140, binding = slot) uniform ...`.
    virtual void bindUniformBuffer(BufferHandle handle,
                                   std::uint32_t slot = 0) = 0;

    /// Bind a texture to a sampler unit, matching the shader's
    /// `layout(binding = slot) uniform sampler2D ...`.
    virtual void bindTexture(TextureHandle handle, std::uint32_t slot = 0) = 0;

    // --- shader reflection + loose uniforms ---------------------------------
    // The data-driven material path: discover a shader's editable parameters,
    // then set them by location on the bound program. Block-backed UBO members
    // (Frame/Lights/Object) report location -1 and are excluded, so this returns
    // exactly the loose uniforms a shader author declared.

    /// The active, settable loose uniforms of a shader program (value types
    /// only; samplers and UBO-block members are excluded).
    virtual std::vector<UniformInfo> reflectUniforms(ShaderHandle handle) = 0;

    /// Set a loose uniform on the CURRENTLY BOUND pipeline's program. `data`
    /// points to the value (1-4 floats, or 1 int) matching `type`.
    virtual void setUniform(int location, UniformType type,
                            const void* data) = 0;

    /// Info log from the most recent createShader (compile/link diagnostics, or
    /// empty on a clean compile). Lets an in-engine shader editor show errors.
    virtual std::string lastShaderCompileLog() const = 0;

    /// Draw `vertexCount` vertices from the bound buffer, starting at
    /// `firstVertex`, using the current pipeline's topology.
    virtual void draw(std::uint32_t vertexCount,
                      std::uint32_t firstVertex = 0) = 0;

    /// Draw using the bound index buffer — lets vertices be reused across
    /// triangles instead of duplicated per triangle.
    virtual void drawIndexed(std::uint32_t indexCount,
                             std::uint32_t firstIndex = 0) = 0;
};

/// Construct the OpenGL 4.5 backend for `window`. The device loads GL through
/// the window's proc loader and drives that window's context. Defined in
/// engine/rhi/backends/gl (the only place that includes a GL header).
std::unique_ptr<IDevice> createGlDevice(platform::IWindow& window);

} // namespace lumina::rhi
