#pragma once

namespace lumina::rhi {

/// A linear RGBA color, components in [0, 1]. Deliberately a tiny POD local to
/// the RHI: M0 has no math library yet (that lands at M2), and clear color is
/// the only vector the RHI needs. When the math lib exists this can become an
/// alias to core::vec4 without changing call sites.
struct Rgba {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;
};

} // namespace lumina::rhi
