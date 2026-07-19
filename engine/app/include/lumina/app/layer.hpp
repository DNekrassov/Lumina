#pragma once

namespace lumina::rhi {
class IDevice;
}

namespace lumina::app {

/// A unit of application behaviour in the Engine's ordered LayerStack — the
/// clean extension point for engine features and user code (game logic, the 2D
/// overlay, debug UI). The Engine drives these hooks each frame; a layer owns
/// its own state and receives exactly the services a given hook needs
/// (dependency injection, no globals):
///
///   onAttach/onDetach : GPU-resource lifetime, bracketed by the device being
///                       alive. Create in onAttach, release in onDetach.
///   onUpdate          : per-frame logic, given the frame delta time.
///   onRender          : issue draws through the RHI (runs after the clear,
///                       before the debug-UI overlay).
///   onGui             : build ImGui widgets (backend-agnostic; no GL here).
///
/// All hooks default to no-ops, so a layer overrides only what it uses.
class Layer {
public:
    virtual ~Layer() = default;

    virtual void onAttach(rhi::IDevice& /*device*/) {}
    virtual void onDetach(rhi::IDevice& /*device*/) {}
    virtual void onUpdate(double /*dtSeconds*/) {}
    virtual void onRender(rhi::IDevice& /*device*/) {}
    virtual void onGui() {}
};

} // namespace lumina::app
