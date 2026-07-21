#include "lumina/renderer/material.hpp"

namespace lumina::renderer {

MaterialParam* Material::find(std::string_view name) {
    for (MaterialParam& p : params) {
        if (p.name == name) {
            return &p;
        }
    }
    return nullptr;
}

const MaterialParam* Material::find(std::string_view name) const {
    for (const MaterialParam& p : params) {
        if (p.name == name) {
            return &p;
        }
    }
    return nullptr;
}

void Material::set(std::string_view name, const core::vec4& value) {
    if (MaterialParam* p = find(name)) {
        p->value = value;
    }
}

bool isColorParamName(std::string_view name) {
    return name.find("olor") != std::string_view::npos ||  // color / Color
           name.find("olour") != std::string_view::npos;   // colour / Colour
}

MaterialParam defaultParamFor(const rhi::UniformInfo& info) {
    MaterialParam p;
    p.name = info.name;
    p.type = info.type;
    p.asColor = (info.type == rhi::UniformType::Vec3 ||
                 info.type == rhi::UniformType::Vec4) &&
                isColorParamName(info.name);
    return p;
}

Material standardMaterial(core::vec3 baseColor, core::vec3 specularColor,
                          float shininess, rhi::TextureHandle albedo) {
    Material m;
    m.shader = kDefaultShader;
    m.albedo = albedo;
    m.params = {
        {kBaseColorParam, rhi::UniformType::Vec3,
         core::vec4{baseColor, 0.0f}, /*asColor=*/true},
        {kSpecularColorParam, rhi::UniformType::Vec3,
         core::vec4{specularColor, 0.0f}, /*asColor=*/true},
        {kShininessParam, rhi::UniformType::Float,
         core::vec4{shininess, 0.0f, 0.0f, 0.0f}, /*asColor=*/false},
    };
    return m;
}

} // namespace lumina::renderer
