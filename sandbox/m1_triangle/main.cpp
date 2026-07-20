// M1 — Hello Triangle.
//
// Draws a triangle *through the RHI*: a vertex buffer, a shader program, and a
// pipeline, all created via descriptors and referenced by handles, then bound
// and drawn each frame. As in M0, this file includes no GLFW/glad/GL — the
// entire GPU path stays behind the RHI. ESC closes the window.

#include "lumina/app/engine.hpp"
#include "lumina/app/layer.hpp"
#include "lumina/rhi/device.hpp"
#include "lumina/rhi/resources.hpp"

#include <imgui.h>

#include <cstddef>
#include <memory>

namespace {

using namespace lumina;

/// Interleaved vertex: clip-space position + RGB color. Standard-layout, so
/// offsetof is well-defined for describing the vertex layout to the RHI.
struct Vertex {
    float pos[2];
    float col[3];
};

// GLSL 4.50 core. The vertex shader passes color through; the fragment shader
// outputs the interpolated color, so the triangle is smoothly shaded.
constexpr const char* kVertexSrc = R"(#version 450 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec3 aColor;
out vec3 vColor;
void main() {
    vColor = aColor;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

constexpr const char* kFragmentSrc = R"(#version 450 core
in vec3 vColor;
out vec4 fragColor;
void main() {
    fragColor = vec4(vColor, 1.0);
}
)";

class TriangleLayer final : public app::Layer {
public:
    void onAttach(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;
        const Vertex vertices[3] = {
            {{0.0f, 0.6f}, {1.0f, 0.2f, 0.2f}},   // top    — red
            {{-0.6f, -0.6f}, {0.2f, 1.0f, 0.2f}}, // left   — green
            {{0.6f, -0.6f}, {0.2f, 0.4f, 1.0f}},  // right  — blue
        };

        // Buffer: bytes are copied into immutable GPU storage at creation, so
        // the local array need not outlive this call.
        rhi::BufferDesc bufferDesc;
        bufferDesc.size = sizeof(vertices);
        bufferDesc.data = vertices;
        bufferDesc.usage = rhi::BufferUsage::Static;
        vbo_ = device.createBuffer(bufferDesc);

        shader_ = device.createShader({kVertexSrc, kFragmentSrc});

        // Pipeline: shader + vertex format + topology. The layout mirrors the
        // Vertex struct; the RHI bakes it into a VAO independent of the buffer.
        rhi::PipelineDesc pipelineDesc;
        pipelineDesc.shader = shader_;
        pipelineDesc.topology = rhi::PrimitiveTopology::Triangles;
        pipelineDesc.vertexLayout.stride = sizeof(Vertex);
        pipelineDesc.vertexLayout.attributes = {
            {0, rhi::VertexFormat::Float2, offsetof(Vertex, pos)},
            {1, rhi::VertexFormat::Float3, offsetof(Vertex, col)},
        };
        pipeline_ = device.createPipeline(pipelineDesc);
    }

    void onUpdate(double dtSeconds) override { dt_ = dtSeconds; }

    void onRender(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;
        device.bindPipeline(pipeline_);
        device.bindVertexBuffer(vbo_);
        device.draw(3);
    }

    void onGui() override {
        // ASCII hyphen, not an em-dash: ImGui's default font has no '—' glyph.
        ImGui::Begin("M1 - Hello Triangle");
        ImGui::Text("%.1f FPS (%.3f ms)", dt_ > 0.0 ? 1.0 / dt_ : 0.0,
                    dt_ * 1000.0);
        ImGui::TextUnformatted("triangle drawn through the RHI (no GL above it)");
        ImGui::End();
    }

    void onDetach(app::LayerContext& context) override {
        rhi::IDevice& device = context.device;
        device.destroyPipeline(pipeline_);
        device.destroyShader(shader_);
        device.destroyBuffer(vbo_);
    }

private:
    rhi::BufferHandle vbo_;
    rhi::ShaderHandle shader_;
    rhi::PipelineHandle pipeline_;
    double dt_ = 0.0;
};

} // namespace

int main() {
    lumina::app::EngineConfig config;
    config.window.width = 1280;
    config.window.height = 720;
    config.window.title = "Lumina — M1 Hello Triangle";
    config.appName = "m1_triangle";

    lumina::app::Engine engine(config);
    engine.pushLayer(std::make_unique<TriangleLayer>());
    engine.run();

    return 0;
}
