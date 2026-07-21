#include "lumina/renderer/forward_renderer.hpp"

#include "lumina/core/assert.hpp"
#include "lumina/core/log.hpp"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

namespace lumina::renderer {

namespace {

constexpr const char* kVertexSrc = R"(#version 450 core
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
)";

// The fragment body has MAX_POINT_LIGHTS prepended from the C++ constant, so
// the shader's array size can never drift from LightsBlock's.
constexpr const char* kFragmentBody = R"(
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
layout(std140, binding = 3) uniform MaterialBlock {
    vec4 uBaseColor;   // xyz color
    vec4 uSpecular;    // xyz specular color, w = shininess
};
layout(binding = 0) uniform sampler2D uAlbedo;

out vec4 fragColor;

// Blinn-Phong: diffuse (Lambert) + specular via the HALFWAY vector.
// Blinn's halfway form is cheaper than Phong's reflect() and avoids Phong's
// highlight cutting off abruptly at grazing angles.
vec3 shade(vec3 N, vec3 L, vec3 V, vec3 albedo, vec3 lightColor) {
    float diff = max(dot(N, L), 0.0);
    vec3  H    = normalize(L + V);
    float spec = pow(max(dot(N, H), 0.0), max(uSpecular.w, 1.0));
    // A surface facing away from the light must not show a highlight.
    spec = diff > 0.0 ? spec : 0.0;
    return lightColor * (albedo * diff + uSpecular.rgb * spec);
}

void main() {
    // Interpolating unit vectors across a triangle does NOT preserve unit
    // length, so the normal must be renormalised per fragment.
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos.xyz - vWorldPos);

    vec3 albedo = texture(uAlbedo, vUv).rgb * uBaseColor.rgb;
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
)";

std::string buildFragmentSource() {
    return std::string("#version 450 core\n#define MAX_POINT_LIGHTS ") +
           std::to_string(LightSet::kMaxPointLights) + "\n" + kFragmentBody;
}

/// Read a whole file, or return nullopt if it cannot be opened.
std::optional<std::string> readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

/// Insert the engine-owned defines immediately after the `#version` line.
///
/// GLSL requires #version to come first, so the defines cannot simply be
/// prepended. Injecting them here keeps MAX_POINT_LIGHTS a single source of
/// truth in C++ — a shader file that hard-coded it could silently drift from
/// the uniform block the CPU actually uploads.
std::string injectDefines(std::string source) {
    const std::string defines =
        "#define MAX_POINT_LIGHTS " + std::to_string(LightSet::kMaxPointLights) +
        "\n";

    const auto versionPos = source.find("#version");
    if (versionPos == std::string::npos) {
        return defines + source; // no #version: prepend and let GL complain
    }
    const auto lineEnd = source.find('\n', versionPos);
    if (lineEnd == std::string::npos) {
        return source + "\n" + defines;
    }
    source.insert(lineEnd + 1, defines);
    return source;
}

core::vec4 toVec4(core::vec3 v, float w) { return core::vec4{v, w}; }

} // namespace

bool ForwardRenderer::buildPipeline(const std::string& vertexSource,
                                    const std::string& fragmentSource) {
    // Build into LOCALS first. Nothing is swapped in until both the shader and
    // the pipeline succeed, so a failed hot-reload leaves the running frame
    // untouched instead of dropping to a black screen.
    const rhi::ShaderHandle shader =
        device_.createShader({vertexSource, fragmentSource});
    if (!shader.isValid()) {
        return false;
    }

    rhi::PipelineDesc pd;
    pd.shader = shader;
    pd.topology = rhi::PrimitiveTopology::Triangles;
    pd.depthTest = true;
    pd.depthWrite = true;
    pd.cullMode = rhi::CullMode::Back;
    pd.vertexLayout.stride = sizeof(Vertex);
    pd.vertexLayout.attributes = {
        {0, rhi::VertexFormat::Float3, offsetof(Vertex, position)},
        {1, rhi::VertexFormat::Float3, offsetof(Vertex, normal)},
        {2, rhi::VertexFormat::Float2, offsetof(Vertex, uv)},
    };
    const rhi::PipelineHandle pipeline = device_.createPipeline(pd);
    if (!pipeline.isValid()) {
        device_.destroyShader(shader);
        return false;
    }

    // Success: release the old pair and adopt the new one.
    if (standardPipeline_.isValid()) {
        device_.destroyPipeline(standardPipeline_);
    }
    if (standardShader_.isValid()) {
        device_.destroyShader(standardShader_);
    }
    standardShader_ = shader;
    standardPipeline_ = pipeline;
    return true;
}

void ForwardRenderer::reloadShaders() {
    if (shaderPaths_.empty()) {
        return;
    }

    const auto vertexSource = readFile(shaderPaths_.vertex);
    const auto fragmentSource = readFile(shaderPaths_.fragment);
    if (!vertexSource || !fragmentSource) {
        reloadStatus_.state = ShaderReloadStatus::State::Failed;
        reloadStatus_.message = "could not read shader file";
        LUM_LOG_ERROR("shader reload: cannot read {} / {}", shaderPaths_.vertex,
                      shaderPaths_.fragment);
        return;
    }

    if (buildPipeline(injectDefines(*vertexSource),
                      injectDefines(*fragmentSource))) {
        ++reloadStatus_.reloadCount;
        reloadStatus_.state = ShaderReloadStatus::State::Ok;
        reloadStatus_.message = "reloaded";
        LUM_LOG_INFO("shaders reloaded ({})", reloadStatus_.reloadCount);
    } else {
        reloadStatus_.state = ShaderReloadStatus::State::Failed;
        // The GLSL compiler's message goes to the log via the RHI; the HUD just
        // needs to say "it broke, and you are looking at the last good one".
        reloadStatus_.message = "compile failed - see console (previous shader still active)";
        LUM_LOG_WARN("shader reload failed; keeping the previous shader");
    }
}

ForwardRenderer::ForwardRenderer(rhi::IDevice& device, ShaderPaths paths)
    : device_(device), shaderPaths_(std::move(paths)) {
    bool built = false;

    if (!shaderPaths_.empty()) {
        const auto vertexSource = readFile(shaderPaths_.vertex);
        const auto fragmentSource = readFile(shaderPaths_.fragment);
        if (vertexSource && fragmentSource) {
            built = buildPipeline(injectDefines(*vertexSource),
                                  injectDefines(*fragmentSource));
            if (built) {
                reloadStatus_.state = ShaderReloadStatus::State::Ok;
                reloadStatus_.message = "loaded from disk";
                shaderWatcher_.watch(shaderPaths_.vertex);
                shaderWatcher_.watch(shaderPaths_.fragment);
                LUM_LOG_INFO("watching shaders: {} , {}", shaderPaths_.vertex,
                             shaderPaths_.fragment);
            }
        }
        if (!built) {
            // Falling back keeps the engine usable when the files are missing
            // or broken at startup, rather than refusing to run.
            LUM_LOG_WARN("shader files unusable; falling back to embedded sources");
            shaderPaths_ = ShaderPaths{};
        }
    }

    if (!built) {
        built = buildPipeline(kVertexSrc, buildFragmentSource());
        reloadStatus_.state = ShaderReloadStatus::State::Embedded;
        reloadStatus_.message = "using embedded shaders";
    }
    LUM_VERIFY(built, "standard lit shader failed to compile/link");

    // All four blocks are Dynamic: every one is respecified at least once a
    // frame (Object/Material once per draw).
    const auto makeUbo = [&](std::size_t size) {
        rhi::BufferDesc bd;
        bd.size = size;
        bd.usage = rhi::BufferUsage::Dynamic;
        return device_.createBuffer(bd);
    };
    const std::uint32_t whitePixel = 0xFFFFFFFFu;
    rhi::TextureDesc whiteDesc;
    whiteDesc.width = 1;
    whiteDesc.height = 1;
    whiteDesc.format = rhi::TextureFormat::RGBA8;
    whiteDesc.data = &whitePixel;
    whiteDesc.filter = rhi::TextureFilter::Nearest;
    whiteTexture_ = device_.createTexture(whiteDesc);

    frameUbo_ = makeUbo(sizeof(gpu::FrameBlock));
    lightsUbo_ = makeUbo(sizeof(gpu::LightsBlock));
    objectUbo_ = makeUbo(sizeof(gpu::ObjectBlock));
    materialUbo_ = makeUbo(sizeof(gpu::MaterialBlock));

    LUM_LOG_INFO("forward renderer ready (max {} point lights)",
                 LightSet::kMaxPointLights);
}

ForwardRenderer::~ForwardRenderer() {
    device_.destroyTexture(whiteTexture_);
    device_.destroyBuffer(materialUbo_);
    device_.destroyBuffer(objectUbo_);
    device_.destroyBuffer(lightsUbo_);
    device_.destroyBuffer(frameUbo_);
    device_.destroyPipeline(standardPipeline_);
    device_.destroyShader(standardShader_);
}

void ForwardRenderer::begin(const Camera& camera, const LightSet& lights) {
    queue_.clear();

    // Hot-reload check. The watcher throttles itself, so this is a couple of
    // stat() calls a few times a second — nothing next to a frame of rendering.
    if (!shaderPaths_.empty() && !shaderWatcher_.poll().empty()) {
        reloadShaders();
    }

    // --- per-frame block ---
    const gpu::FrameBlock frame{camera.viewProjection(),
                                toVec4(camera.position(), 1.0f)};
    device_.updateBuffer(frameUbo_, &frame, sizeof(frame));

    // --- lights block ---
    gpu::LightsBlock block{};
    const std::size_t pointCount = lights.clampedPointLightCount();
    block.ambient = toVec4(lights.ambient, static_cast<float>(pointCount));
    block.dirDirection =
        toVec4(lights.directional.direction, lights.directional.enabled ? 1.0f : 0.0f);
    block.dirColor = toVec4(lights.directional.color, lights.directional.intensity);

    for (std::size_t i = 0; i < pointCount; ++i) {
        const PointLight& p = lights.pointLights[i];
        block.pointPosition[i] = toVec4(p.position, p.range);
        // A disabled light uploads zero intensity — simpler and branch-free on
        // the GPU compared with compacting the array.
        block.pointColor[i] = toVec4(p.color, p.enabled ? p.intensity : 0.0f);
    }
    device_.updateBuffer(lightsUbo_, &block, sizeof(block));

    // Frame and Lights stay bound for the whole frame; only Object/Material are
    // rebound per draw.
    device_.bindUniformBuffer(frameUbo_, kFrameBinding);
    device_.bindUniformBuffer(lightsUbo_, kLightsBinding);
}

void ForwardRenderer::submit(const Mesh& mesh, const Material& material,
                             const core::mat4& transform) {
    queue_.push_back(DrawItem{mesh, material, transform});
}

void ForwardRenderer::end() {
    for (const DrawItem& item : queue_) {
        // A material may bring its own pipeline; otherwise use the standard one.
        const rhi::PipelineHandle pipeline =
            item.material.pipelineOverride.isValid()
                ? item.material.pipelineOverride
                : standardPipeline_;
        device_.bindPipeline(pipeline);

        const gpu::ObjectBlock object{item.transform,
                                      core::normalMatrix(item.transform)};
        device_.updateBuffer(objectUbo_, &object, sizeof(object));

        const gpu::MaterialBlock material{
            toVec4(item.material.baseColor, 1.0f),
            toVec4(item.material.specularColor, item.material.shininess)};
        device_.updateBuffer(materialUbo_, &material, sizeof(material));

        device_.bindUniformBuffer(objectUbo_, kObjectBinding);
        device_.bindUniformBuffer(materialUbo_, kMaterialBinding);
        // Always bind SOMETHING: the shader unconditionally samples uAlbedo,
        // so an untextured material must still get a valid texture bound.
        device_.bindTexture(item.material.albedo.isValid()
                                ? item.material.albedo
                                : whiteTexture_,
                            kAlbedoTextureUnit);

        device_.bindVertexBuffer(item.mesh.vertexBuffer);
        device_.bindIndexBuffer(item.mesh.indexBuffer, item.mesh.indexType);
        device_.drawIndexed(item.mesh.indexCount);
    }
    queue_.clear();
}

} // namespace lumina::renderer
