#pragma once

#include "lumina/rhi/types.hpp"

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
};

/// Construct the OpenGL 4.5 backend for `window`. The device loads GL through
/// the window's proc loader and drives that window's context. Defined in
/// engine/rhi/backends/gl (the only place that includes a GL header).
std::unique_ptr<IDevice> createGlDevice(platform::IWindow& window);

} // namespace lumina::rhi
