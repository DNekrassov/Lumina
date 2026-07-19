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

    // --- Resource creation: descriptors in, handles out ---------------------
    // The returned handle indexes a backend-owned slot-map. An invalid handle
    // means creation failed (e.g. a shader that would not compile) — the info
    // log is emitted via core::Log so failures are loud.

    virtual BufferHandle createBuffer(const BufferDesc& desc) = 0;
    virtual ShaderHandle createShader(const ShaderDesc& desc) = 0;
    virtual PipelineHandle createPipeline(const PipelineDesc& desc) = 0;

    virtual void destroyBuffer(BufferHandle handle) = 0;
    virtual void destroyShader(ShaderHandle handle) = 0;
    virtual void destroyPipeline(PipelineHandle handle) = 0;

    // --- Immediate-mode draw ------------------------------------------------
    // Thin bind/draw primitives. Sorting/batching is a renderer-layer concern
    // (the RenderQueue, M3) built on top of these, not baked in here.

    /// Bind a pipeline: its shader program + vertex format become current.
    virtual void bindPipeline(PipelineHandle handle) = 0;

    /// Bind a vertex buffer to a layout binding slot of the current pipeline.
    virtual void bindVertexBuffer(BufferHandle handle,
                                  std::uint32_t binding = 0) = 0;

    /// Draw `vertexCount` vertices from the bound buffer, starting at
    /// `firstVertex`, using the current pipeline's topology.
    virtual void draw(std::uint32_t vertexCount,
                      std::uint32_t firstVertex = 0) = 0;
};

/// Construct the OpenGL 4.5 backend for `window`. The device loads GL through
/// the window's proc loader and drives that window's context. Defined in
/// engine/rhi/backends/gl (the only place that includes a GL header).
std::unique_ptr<IDevice> createGlDevice(platform::IWindow& window);

} // namespace lumina::rhi
