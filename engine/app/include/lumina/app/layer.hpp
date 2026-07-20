#pragma once

namespace lumina::rhi {
class IDevice;
}
namespace lumina::assets {
class ResourceManager;
}

namespace lumina::app {

/// The engine services a layer can reach during a frame.
///
/// This exists so adding a service later does not change every Layer signature
/// again: when input, the scene graph, or audio arrive, they become fields here
/// and existing layers keep compiling. References, not pointers — every service
/// is owned by the Engine and outlives the layers.
struct LayerContext {
    rhi::IDevice& device;
    assets::ResourceManager& resources;
};

/// A unit of application behaviour in the Engine's ordered LayerStack — the
/// clean extension point for engine features and user code (game logic, the 2D
/// overlay, debug UI). The Engine drives these hooks each frame; a layer owns
/// its own state and receives services through LayerContext:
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

    virtual void onAttach(LayerContext& /*context*/) {}
    virtual void onDetach(LayerContext& /*context*/) {}
    virtual void onUpdate(double /*dtSeconds*/) {}
    virtual void onRender(LayerContext& /*context*/) {}
    virtual void onGui() {}
};

} // namespace lumina::app
