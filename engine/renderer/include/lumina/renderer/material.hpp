#pragma once

#include "lumina/core/math/math.hpp"
#include "lumina/rhi/resources.hpp"

namespace lumina::renderer {

/// Surface appearance: the parameters the standard lit shader uses, plus its
/// textures.
///
/// A Material is normally pure data — the ForwardRenderer owns the shading
/// program. That's what lets an asset loader (M3b) produce renderable materials
/// from a glTF file without authoring any shaders.
///
/// `pipelineOverride` is the escape hatch: leave it invalid (the default) to use
/// the renderer's standard Blinn-Phong pipeline, or supply your own for a
/// skybox / unlit-debug / experimental shader. An override MUST honour the
/// shader contract documented in forward_renderer.hpp (UBO binding points,
/// std140 layouts, texture units, vertex layout) — nothing validates it.
struct Material {
    core::vec3 baseColor{1.0f, 1.0f, 1.0f};
    core::vec3 specularColor{1.0f, 1.0f, 1.0f};

    /// Blinn-Phong specular exponent: higher = tighter, glossier highlight.
    float shininess = 32.0f;

    /// Sampled at texture unit 0 and multiplied by baseColor.
    rhi::TextureHandle albedo;

    /// Invalid (default) => use the renderer's standard pipeline.
    rhi::PipelineHandle pipelineOverride;
};

} // namespace lumina::renderer
