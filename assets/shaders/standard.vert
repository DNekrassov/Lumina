#version 450 core

// Lumina standard lit shader — vertex stage.
//
// Edit and save this file while a demo is running: it is watched and reloaded
// live. If it fails to compile, the previously working shader keeps rendering
// and the error is reported (see the console and the demo's HUD).
//
// This must honour the shader contract in
// engine/renderer/include/lumina/renderer/forward_renderer.hpp — attribute
// locations, uniform block bindings and std140 layouts are fixed.

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;

layout(std140, binding = 0) uniform Frame {
    mat4 uViewProj;
    vec4 uCameraPos;
};
layout(std140, binding = 2) uniform Object {
    mat4 uModel;
    mat4 uNormalMatrix;
};

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorldPos = world.xyz;
    // Normals need the inverse-transpose, not the model matrix, or non-uniform
    // scale breaks perpendicularity.
    vNormal = mat3(uNormalMatrix) * aNormal;
    vUv = aUv;
    gl_Position = uViewProj * world;
}
