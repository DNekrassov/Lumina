#include "lumina/overlay2d/sprite_batch.hpp"

#include "lumina/core/assert.hpp"
#include "lumina/core/log.hpp"

#include <cstddef>
#include <cstdint>

namespace lumina::overlay2d {

namespace {

constexpr const char* kVertexSrc = R"(#version 450 core
layout(location = 0) in vec2 aPosition;   // in PIXELS
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aColor;

layout(std140, binding = 0) uniform Overlay {
    mat4 uProjection;
};

out vec2 vUv;
out vec4 vColor;

void main() {
    vUv = aUv;
    vColor = aColor;
    // The ortho projection converts pixels to clip space, so nothing upstream
    // has to care about the framebuffer size.
    gl_Position = uProjection * vec4(aPosition, 0.0, 1.0);
}
)";

constexpr const char* kFragmentSrc = R"(#version 450 core
in vec2 vUv;
in vec4 vColor;

layout(binding = 0) uniform sampler2D uTexture;

out vec4 fragColor;

void main() {
    // Glyph atlases store white RGB with coverage in alpha, so text and sprites
    // both work out as a plain texture * tint multiply — one shader for both.
    fragColor = texture(uTexture, vUv) * vColor;
}
)";

/// The overlay's single uniform block: just the projection.
struct OverlayBlock {
    core::mat4 projection;
};
static_assert(sizeof(OverlayBlock) % 16 == 0);

} // namespace

SpriteBatch::SpriteBatch(rhi::IDevice& device, std::size_t maxQuads)
    : device_(device), maxQuads_(maxQuads) {
    shader_ = device_.createShader({kVertexSrc, kFragmentSrc});
    LUM_VERIFY(shader_.isValid(), "overlay shader failed to compile/link");

    rhi::PipelineDesc pd;
    pd.shader = shader_;
    pd.topology = rhi::PrimitiveTopology::Triangles;
    // The overlay draws OVER the finished 3D frame: no depth test (it must not
    // be occluded by scene geometry), no depth writes (it must not occlude
    // anything later), no culling (2D quad winding is not meaningful), and
    // alpha blending for transparency and antialiased glyph edges.
    pd.depthTest = false;
    pd.depthWrite = false;
    pd.cullMode = rhi::CullMode::None;
    pd.blend = rhi::BlendMode::Alpha;
    pd.vertexLayout.stride = sizeof(Vertex2D);
    pd.vertexLayout.attributes = {
        {0, rhi::VertexFormat::Float2, offsetof(Vertex2D, position)},
        {1, rhi::VertexFormat::Float2, offsetof(Vertex2D, uv)},
        {2, rhi::VertexFormat::Float4, offsetof(Vertex2D, color)},
    };
    pipeline_ = device_.createPipeline(pd);
    LUM_VERIFY(pipeline_.isValid(), "overlay pipeline creation failed");

    // Vertices are respecified every flush; indices never change.
    rhi::BufferDesc vb;
    vb.size = maxQuads_ * 4 * sizeof(Vertex2D);
    vb.usage = rhi::BufferUsage::Dynamic;
    vertexBuffer_ = device_.createBuffer(vb);

    // Quad topology is fixed: quad i always uses i*4 + {0,1,2, 2,3,0}. Building
    // this once means a flush only ever uploads vertices.
    std::vector<std::uint32_t> indices;
    indices.reserve(maxQuads_ * 6);
    for (std::size_t q = 0; q < maxQuads_; ++q) {
        const auto base = static_cast<std::uint32_t>(q * 4);
        for (std::uint32_t offset : {0u, 1u, 2u, 2u, 3u, 0u}) {
            indices.push_back(base + offset);
        }
    }
    rhi::BufferDesc ib;
    ib.size = indices.size() * sizeof(std::uint32_t);
    ib.data = indices.data();
    ib.usage = rhi::BufferUsage::Static;
    indexBuffer_ = device_.createBuffer(ib);

    rhi::BufferDesc ub;
    ub.size = sizeof(OverlayBlock);
    ub.usage = rhi::BufferUsage::Dynamic;
    uniformBuffer_ = device_.createBuffer(ub);

    // Untextured quads sample a white pixel, so solid colours and textures take
    // the identical shader path.
    const std::uint32_t white = 0xFFFFFFFFu;
    rhi::TextureDesc td;
    td.width = 1;
    td.height = 1;
    td.format = rhi::TextureFormat::RGBA8;
    td.data = &white;
    td.filter = rhi::TextureFilter::Nearest;
    whiteTexture_ = device_.createTexture(td);

    vertices_.reserve(maxQuads_ * 4);
}

SpriteBatch::~SpriteBatch() {
    device_.destroyTexture(whiteTexture_);
    device_.destroyBuffer(uniformBuffer_);
    device_.destroyBuffer(indexBuffer_);
    device_.destroyBuffer(vertexBuffer_);
    device_.destroyPipeline(pipeline_);
    device_.destroyShader(shader_);
}

void SpriteBatch::begin(int framebufferWidth, int framebufferHeight) {
    vertices_.clear();
    currentTexture_ = rhi::TextureHandle::invalid();
    drawCallCount_ = 0;
    quadCount_ = 0;
    active_ = true;

    // Top-left origin, y down, units in pixels. Note bottom/top are swapped
    // relative to the usual maths convention — that is what flips the axis.
    const OverlayBlock block{core::ortho(
        0.0f, static_cast<float>(framebufferWidth),
        static_cast<float>(framebufferHeight), 0.0f, -1.0f, 1.0f)};
    device_.updateBuffer(uniformBuffer_, &block, sizeof(block));
}

void SpriteBatch::appendQuad(const Rect& rect, const Rect& uv,
                             const core::vec4& color,
                             rhi::TextureHandle texture) {
    LUM_ASSERT(active_, "SpriteBatch::begin() must be called before drawing");

    // A draw call samples ONE texture, so a change forces a flush. Same when
    // the buffer is full.
    if (texture != currentTexture_ || vertices_.size() / 4 >= maxQuads_) {
        flush();
        currentTexture_ = texture;
    }

    const float x0 = rect.x;
    const float y0 = rect.y;
    const float x1 = rect.x + rect.width;
    const float y1 = rect.y + rect.height;
    const float u0 = uv.x;
    const float v0 = uv.y;
    const float u1 = uv.x + uv.width;
    const float v1 = uv.y + uv.height;

    // Wound to match the shared index pattern {0,1,2, 2,3,0}.
    vertices_.push_back({{x0, y0}, {u0, v0}, color});
    vertices_.push_back({{x1, y0}, {u1, v0}, color});
    vertices_.push_back({{x1, y1}, {u1, v1}, color});
    vertices_.push_back({{x0, y1}, {u0, v1}, color});
    ++quadCount_;
}

void SpriteBatch::drawQuad(const Rect& rect, rhi::TextureHandle texture,
                           const core::vec4& color, const Rect& uv) {
    appendQuad(rect, uv, color, texture.isValid() ? texture : whiteTexture_);
}

void SpriteBatch::drawRect(const Rect& rect, const core::vec4& color) {
    appendQuad(rect, Rect{0, 0, 1, 1}, color, whiteTexture_);
}

float SpriteBatch::drawText(const Font& font, std::string_view text,
                            core::vec2 position, const core::vec4& color) {
    // Glyph offsets are relative to the BASELINE, but callers think in terms of
    // a top-left corner, so drop down by the ascent once here.
    const float baselineY = position.y + font.ascent();
    float cursorX = position.x;

    for (char c : text) {
        const Glyph* glyph = font.glyph(c);
        if (glyph == nullptr) {
            continue; // outside the baked range
        }
        // Space and other blank glyphs advance without producing geometry.
        if (glyph->size.x > 0.0f && glyph->size.y > 0.0f) {
            const Rect rect{cursorX + glyph->offset.x,
                            baselineY + glyph->offset.y, glyph->size.x,
                            glyph->size.y};
            const Rect uv{glyph->uvMin.x, glyph->uvMin.y,
                          glyph->uvMax.x - glyph->uvMin.x,
                          glyph->uvMax.y - glyph->uvMin.y};
            // Every glyph samples the same atlas, so a whole line stays in one
            // batch and costs a single draw call.
            appendQuad(rect, uv, color, font.atlas());
        }
        cursorX += glyph->advance;
    }
    return cursorX - position.x;
}

void SpriteBatch::flush() {
    if (vertices_.empty() || !currentTexture_.isValid()) {
        vertices_.clear();
        return;
    }

    device_.updateBuffer(vertexBuffer_, vertices_.data(),
                         vertices_.size() * sizeof(Vertex2D));

    device_.bindPipeline(pipeline_);
    device_.bindVertexBuffer(vertexBuffer_);
    device_.bindIndexBuffer(indexBuffer_, rhi::IndexType::UInt32);
    device_.bindUniformBuffer(uniformBuffer_, 0);
    device_.bindTexture(currentTexture_, 0);

    const auto quads = static_cast<std::uint32_t>(vertices_.size() / 4);
    device_.drawIndexed(quads * 6);
    ++drawCallCount_;

    vertices_.clear();
}

void SpriteBatch::end() {
    flush();
    active_ = false;
}

} // namespace lumina::overlay2d
