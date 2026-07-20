// M2 — Spinning textured cube.
//
// Everything M1 lacked, in one demo: a perspective camera, a 3D transform
// animated over time, an indexed mesh, a texture, a uniform buffer, and depth
// testing. As always: no GLFW, no glad, no GL headers — the whole GPU path
// stays behind the RHI. ESC closes the window.

#include "lumina/app/engine.hpp"
#include "lumina/app/layer.hpp"
#include "lumina/core/math/math.hpp"
#include "lumina/renderer/camera.hpp"
#include "lumina/rhi/device.hpp"
#include "lumina/rhi/resources.hpp"

#include <imgui.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace {

using namespace lumina;
using core::vec2;
using core::vec3;

struct Vertex {
    vec3 position;
    vec2 uv;
};

/// Mirrors the shader's std140 uniform block. Two mat4s are each a multiple of
/// 16 bytes, so C++ and std140 layouts agree with no padding needed — a
/// deliberately simple first uniform block.
struct FrameUniforms {
    core::mat4 viewProj;
    core::mat4 model;
};

constexpr const char* kVertexSrc = R"(#version 450 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aUv;

layout(std140, binding = 0) uniform Frame {
    mat4 uViewProj;
    mat4 uModel;
};

out vec2 vUv;

void main() {
    vUv = aUv;
    // Right-to-left: model places the cube in the world, viewProj puts the
    // world in front of the camera and applies perspective.
    gl_Position = uViewProj * uModel * vec4(aPos, 1.0);
}
)";

constexpr const char* kFragmentSrc = R"(#version 450 core
in vec2 vUv;
layout(binding = 0) uniform sampler2D uTexture;
out vec4 fragColor;

void main() {
    fragColor = texture(uTexture, vUv);
}
)";

/// A cube needs 24 vertices, not 8: each corner appears on three faces with a
/// different UV each time, and a vertex carries exactly one UV. Faces are wound
/// counter-clockwise as seen from outside, so back-face culling keeps them.
std::vector<Vertex> makeCubeVertices() {
    constexpr float h = 0.5f;
    return {
        // +Z (front)
        {{-h, -h, h}, {0, 0}}, {{h, -h, h}, {1, 0}},
        {{h, h, h}, {1, 1}},   {{-h, h, h}, {0, 1}},
        // -Z (back)
        {{h, -h, -h}, {0, 0}}, {{-h, -h, -h}, {1, 0}},
        {{-h, h, -h}, {1, 1}}, {{h, h, -h}, {0, 1}},
        // -X (left)
        {{-h, -h, -h}, {0, 0}}, {{-h, -h, h}, {1, 0}},
        {{-h, h, h}, {1, 1}},   {{-h, h, -h}, {0, 1}},
        // +X (right)
        {{h, -h, h}, {0, 0}},   {{h, -h, -h}, {1, 0}},
        {{h, h, -h}, {1, 1}},   {{h, h, h}, {0, 1}},
        // -Y (bottom)
        {{-h, -h, -h}, {0, 0}}, {{h, -h, -h}, {1, 0}},
        {{h, -h, h}, {1, 1}},   {{-h, -h, h}, {0, 1}},
        // +Y (top)
        {{-h, h, h}, {0, 0}},   {{h, h, h}, {1, 0}},
        {{h, h, -h}, {1, 1}},   {{-h, h, -h}, {0, 1}},
    };
}

/// Two triangles per face over the 4 shared vertices — this reuse is exactly
/// what an index buffer buys: 36 indices instead of 36 full vertices.
std::vector<std::uint16_t> makeCubeIndices() {
    std::vector<std::uint16_t> indices;
    indices.reserve(36);
    for (std::uint16_t face = 0; face < 6; ++face) {
        const std::uint16_t base = static_cast<std::uint16_t>(face * 4);
        for (std::uint16_t i : {0, 1, 2, 2, 3, 0}) {
            indices.push_back(static_cast<std::uint16_t>(base + i));
        }
    }
    return indices;
}

/// Generated rather than loaded from disk: file decoding belongs to the assets
/// layer (M3). This keeps M2 about the GPU texture path.
std::vector<std::uint32_t> makeCheckerboard(int size, int checkPixels) {
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(size * size));
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const bool light = ((x / checkPixels) + (y / checkPixels)) % 2 == 0;
            // 0xAABBGGRR byte order for RGBA8 on a little-endian machine.
            pixels[static_cast<std::size_t>(y * size + x)] =
                light ? 0xFFF0F0F0u : 0xFF303840u;
        }
    }
    return pixels;
}

class CubeLayer final : public app::Layer {
public:
    void onAttach(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;
        const auto vertices = makeCubeVertices();
        const auto indices = makeCubeIndices();
        indexCount_ = static_cast<std::uint32_t>(indices.size());

        rhi::BufferDesc vb;
        vb.size = vertices.size() * sizeof(Vertex);
        vb.data = vertices.data();
        vertexBuffer_ = device.createBuffer(vb);

        rhi::BufferDesc ib;
        ib.size = indices.size() * sizeof(std::uint16_t);
        ib.data = indices.data();
        indexBuffer_ = device.createBuffer(ib);

        // Dynamic: rewritten every frame with fresh matrices.
        rhi::BufferDesc ub;
        ub.size = sizeof(FrameUniforms);
        ub.usage = rhi::BufferUsage::Dynamic;
        uniformBuffer_ = device.createBuffer(ub);

        // Two textures differing only in filter, so the GUI toggle can swap
        // between them by handle — no resource mutation needed.
        const auto pixels = makeCheckerboard(kTextureSize, kCheckPixels);
        rhi::TextureDesc td;
        td.width = kTextureSize;
        td.height = kTextureSize;
        td.format = rhi::TextureFormat::RGBA8;
        td.data = pixels.data();
        td.wrap = rhi::TextureWrap::Repeat;

        td.filter = rhi::TextureFilter::Linear;
        textureLinear_ = device.createTexture(td);
        td.filter = rhi::TextureFilter::Nearest;
        textureNearest_ = device.createTexture(td);

        shader_ = device.createShader({kVertexSrc, kFragmentSrc});

        rhi::PipelineDesc pd;
        pd.shader = shader_;
        pd.topology = rhi::PrimitiveTopology::Triangles;
        pd.depthTest = true;  // without this the cube's far faces overpaint
        pd.depthWrite = true;
        pd.cullMode = rhi::CullMode::Back;
        pd.vertexLayout.stride = sizeof(Vertex);
        pd.vertexLayout.attributes = {
            {0, rhi::VertexFormat::Float3, offsetof(Vertex, position)},
            {1, rhi::VertexFormat::Float2, offsetof(Vertex, uv)},
        };
        pipeline_ = device.createPipeline(pd);

        camera_.lookAt(vec3{2.2f, 1.8f, 3.0f}, vec3{0.0f, 0.0f, 0.0f});
        camera_.setPerspective(core::radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
    }

    void onUpdate(double dtSeconds) override {
        dt_ = dtSeconds;
        if (paused_) {
            return;
        }
        // Compose orientation as a quaternion and renormalise, rather than
        // accumulating an angle into a matrix — this is the form that stays
        // well-conditioned over thousands of frames.
        const auto step = core::fromAxisAngle(
            core::normalize(vec3{0.3f, 1.0f, 0.15f}),
            static_cast<float>(dtSeconds) * speed_);
        orientation_ = core::normalize(step * orientation_);
    }

    void onRender(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;
        const auto size = device.framebufferSize();
        if (size.height > 0) {
            camera_.setAspect(static_cast<float>(size.width) /
                              static_cast<float>(size.height));
        }

        const FrameUniforms uniforms{camera_.viewProjection(),
                                     core::toMat4(orientation_)};
        device.updateBuffer(uniformBuffer_, &uniforms, sizeof(uniforms));

        device.bindPipeline(pipeline_);
        device.bindVertexBuffer(vertexBuffer_);
        device.bindIndexBuffer(indexBuffer_, rhi::IndexType::UInt16);
        device.bindUniformBuffer(uniformBuffer_, 0);
        device.bindTexture(nearest_ ? textureNearest_ : textureLinear_, 0);
        device.drawIndexed(indexCount_);
    }

    void onGui() override {
        ImGui::Begin("M2 - Spinning Cube");
        ImGui::Text("%.1f FPS (%.3f ms)", dt_ > 0.0 ? 1.0 / dt_ : 0.0,
                    dt_ * 1000.0);
        ImGui::Separator();
        ImGui::Checkbox("paused", &paused_);
        ImGui::SliderFloat("speed", &speed_, 0.0f, 4.0f);
        ImGui::Checkbox("nearest filter", &nearest_);
        ImGui::Separator();
        ImGui::Text("24 vertices, %u indices", indexCount_);
        ImGui::TextUnformatted("indexed draw + UBO + texture via the RHI");
        ImGui::End();
    }

    void onDetach(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;
        device.destroyPipeline(pipeline_);
        device.destroyShader(shader_);
        device.destroyTexture(textureNearest_);
        device.destroyTexture(textureLinear_);
        device.destroyBuffer(uniformBuffer_);
        device.destroyBuffer(indexBuffer_);
        device.destroyBuffer(vertexBuffer_);
    }

private:
    static constexpr int kTextureSize = 64;
    static constexpr int kCheckPixels = 8;

    rhi::BufferHandle vertexBuffer_;
    rhi::BufferHandle indexBuffer_;
    rhi::BufferHandle uniformBuffer_;
    rhi::TextureHandle textureLinear_;
    rhi::TextureHandle textureNearest_;
    rhi::ShaderHandle shader_;
    rhi::PipelineHandle pipeline_;
    std::uint32_t indexCount_ = 0;

    renderer::Camera camera_;
    core::quat orientation_ = core::quat::identity();

    float speed_ = 1.0f;
    bool paused_ = false;
    bool nearest_ = false;
    double dt_ = 0.0;
};

} // namespace

int main() {
    lumina::app::EngineConfig config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "Lumina — M2 Spinning Cube";
    config.appName = "m2_cube";

    lumina::app::Engine engine(config);
    engine.pushLayer(std::make_unique<CubeLayer>());
    engine.run();

    return 0;
}
