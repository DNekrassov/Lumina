#version 450 core

// Lumina standard lit shader — fragment stage (Blinn-Phong).
//
// Edit and save this file while a demo is running: it is watched and reloaded
// live. You can also edit it from the in-engine Shader panel (M6+ editor). If it
// fails to compile, the previously working shader keeps rendering and the error
// is reported (console + the editor's inline log).
//
// MATERIAL parameters are LOOSE uniforms (uBaseColor / uSpecularColor /
// uShininess) rather than a UBO block — that is what lets the engine reflect
// them and auto-generate the inspector. Add your own `uniform` here and it shows
// up as an editable widget on any material using this shader.
//
// MAX_POINT_LIGHTS is INJECTED by the C++ side after the #version line, from
// renderer::LightSet::kMaxPointLights — do not define it here, or the array
// size could silently drift from the uniform block the CPU uploads.

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;

layout(std140, binding = 0) uniform Frame {
    mat4 uViewProj;
    vec4 uCameraPos;
};
layout(std140, binding = 1) uniform Lights {
    vec4 uAmbient;                          // xyz ambient, w = point count
    vec4 uDirDirection;                     // xyz direction, w = enabled
    vec4 uDirColor;                         // xyz color, w = intensity
    vec4 uPointPosition[MAX_POINT_LIGHTS];  // xyz position, w = range
    vec4 uPointColor[MAX_POINT_LIGHTS];     // xyz color, w = intensity
};

// Material parameters — loose uniforms, reflected into the editor inspector.
uniform vec3  uBaseColor;
uniform vec3  uSpecularColor;
uniform float uShininess;

layout(binding = 0) uniform sampler2D uAlbedo;

out vec4 fragColor;

// Blinn-Phong: diffuse (Lambert) + specular via the HALFWAY vector.
// Blinn's halfway form is cheaper than Phong's reflect() and avoids Phong's
// highlight cutting off abruptly at grazing angles.
vec3 shade(vec3 N, vec3 L, vec3 V, vec3 albedo, vec3 lightColor) {
    float diff = max(dot(N, L), 0.0);
    vec3  H    = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), max(uShininess, 1.0));
    // A surface facing away from the light must not show a highlight.
    spec = diff > 0.0 ? spec : 0.0;
    return lightColor * (albedo * diff + uSpecularColor * spec);
}

void main() {
    // Interpolating unit vectors across a triangle does NOT preserve unit
    // length, so the normal must be renormalised per fragment.
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos.xyz - vWorldPos);

    vec3 albedo = texture(uAlbedo, vUv).rgb * uBaseColor;
    vec3 color  = uAmbient.rgb * albedo;

    if (uDirDirection.w > 0.5) {
        // L points FROM the surface TOWARD the light, hence the negation.
        vec3 L = normalize(-uDirDirection.xyz);
        color += shade(N, L, V, albedo, uDirColor.rgb * uDirColor.w);
    }

    int count = int(uAmbient.w);
    for (int i = 0; i < count && i < MAX_POINT_LIGHTS; ++i) {
        vec3  toLight = uPointPosition[i].xyz - vWorldPos;
        float dist    = length(toLight);
        vec3  L       = toLight / max(dist, 1e-4);

        // Smooth falloff that reaches exactly zero at `range`, so a light has
        // bounded influence (unlike true inverse-square, which never does).
        float range = max(uPointPosition[i].w, 1e-4);
        float atten = clamp(1.0 - (dist * dist) / (range * range), 0.0, 1.0);
        atten *= atten;

        color += shade(N, L, V, albedo, uPointColor[i].rgb * uPointColor[i].w) * atten;
    }

    fragColor = vec4(color, 1.0);
}
