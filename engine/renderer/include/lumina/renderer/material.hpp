#pragma once

#include "lumina/core/math/math.hpp"
#include "lumina/rhi/resources.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace lumina::renderer {

/// Stable index of a shader in the ForwardRenderer's registry. 0 is the built-in
/// lit shader. A material references THIS rather than a raw rhi::ShaderHandle
/// because live editing recompiles a shader into a new GL program — the id stays
/// valid across recompiles, the program behind it is swapped in place.
using ShaderId = std::uint32_t;
inline constexpr ShaderId kDefaultShader = 0;

/// One editable material parameter: a shader uniform's name, type and value.
///
/// `value` is a vec4 holding the used components (float in .x, vec3 in .xyz, …),
/// which avoids a variant while still covering every ParamType. `asColor` is a
/// hint for the editor to show a colour picker instead of drag-floats.
struct MaterialParam {
    std::string name;
    rhi::UniformType type = rhi::UniformType::Float;
    core::vec4 value{0.0f, 0.0f, 0.0f, 0.0f};
    bool asColor = false;
};

/// Surface appearance, data-driven: WHICH shader shades it, that shader's
/// parameter VALUES, and its textures.
///
/// A material is {a shader} + {named parameter values}. `params` is the single
/// source of truth — the ForwardRenderer uploads each as a loose uniform, and
/// the editor inspector renders a widget per entry. The list is filled either
/// statically (standardMaterial — so the async glTF loader needs no GL) or by
/// reflecting an authored shader on the main thread.
struct Material {
    ShaderId shader = kDefaultShader;
    std::vector<MaterialParam> params;
    rhi::TextureHandle albedo; ///< sampler unit 0 (textures stay fixed for now)

    MaterialParam* find(std::string_view name);
    const MaterialParam* find(std::string_view name) const;

    /// Set a parameter's value by name (no-op if the shader has no such param).
    void set(std::string_view name, const core::vec4& value);
};

/// The names of the built-in lit shader's loose material uniforms — the single
/// source of truth shared by standardMaterial() and the shader source.
inline constexpr const char* kBaseColorParam = "uBaseColor";
inline constexpr const char* kSpecularColorParam = "uSpecularColor";
inline constexpr const char* kShininessParam = "uShininess";

/// Build a standard (Blinn-Phong) material with NO GL calls — the async glTF
/// loader and the demos use this. Its params mirror the default lit shader's
/// loose uniforms, so it renders identically to the old fixed Material.
Material standardMaterial(core::vec3 baseColor = {1.0f, 1.0f, 1.0f},
                          core::vec3 specularColor = {1.0f, 1.0f, 1.0f},
                          float shininess = 32.0f,
                          rhi::TextureHandle albedo = {});

/// Whether a uniform name reads like a colour — the inspector then shows a colour
/// picker instead of drag-floats. A cheap substring heuristic ("color"/"colour").
bool isColorParamName(std::string_view name);

/// A default parameter for a reflected uniform: zero value, colour hint from the
/// name. Shared by ForwardRenderer::makeMaterial and the editor's reconcile so
/// the two agree on how a reflected uniform becomes an editable param.
MaterialParam defaultParamFor(const rhi::UniformInfo& info);

} // namespace lumina::renderer
