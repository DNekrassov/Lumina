#pragma once

#include "lumina/core/math/math.hpp"
#include "lumina/overlay2d/font.hpp"
#include "lumina/rhi/device.hpp"
#include "lumina/rhi/resources.hpp"

#include <cstddef>
#include <string_view>
#include <vector>

namespace lumina::overlay2d {

/// An axis-aligned rectangle in pixels (top-left origin, y down).
struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

/// Vertex format for 2D geometry. Position is in PIXELS, not clip space — the
/// orthographic projection set in begin() does the conversion.
struct Vertex2D {
    core::vec2 position;
    core::vec2 uv;
    core::vec4 color;
};

/// Batches textured quads so a whole overlay costs a handful of draw calls.
///
/// The naive alternative — one draw per sprite — makes a HUD's cost scale with
/// how many elements it has, and a 40-character readout would be 40 draws. Here
/// quads accumulate into one CPU-side array and are flushed only when something
/// forces it:
///
///   * the texture changes (a draw call can only sample one texture), or
///   * the batch reaches capacity.
///
/// So an entire line of text is ONE draw, because every glyph samples the same
/// font atlas. Sorting HUD elements by texture is therefore the difference
/// between 2 draws and 200 — which is why drawCallCount() is exposed.
///
/// Coordinates are screen pixels with the origin at the TOP-LEFT and y growing
/// downward, matching every 2D UI convention.
class SpriteBatch {
public:
    /// `maxQuads` sizes the vertex buffer; exceeding it mid-frame simply forces
    /// an extra flush rather than dropping anything.
    SpriteBatch(rhi::IDevice& device, std::size_t maxQuads = 2048);
    ~SpriteBatch();

    SpriteBatch(const SpriteBatch&) = delete;
    SpriteBatch& operator=(const SpriteBatch&) = delete;

    /// Start a frame's overlay. Builds the orthographic projection for the
    /// current framebuffer size, so the HUD stays pinned across resizes.
    void begin(int framebufferWidth, int framebufferHeight);

    /// Queue a textured quad. `uv` defaults to the whole texture.
    void drawQuad(const Rect& rect, rhi::TextureHandle texture,
                  const core::vec4& color = core::vec4{1, 1, 1, 1},
                  const Rect& uv = Rect{0, 0, 1, 1});

    /// Queue an untextured (solid colour) quad — panels, bars, crosshairs.
    void drawRect(const Rect& rect, const core::vec4& color);

    /// Queue a line of text with its TOP-LEFT at `position`.
    /// Returns the advance width in pixels.
    float drawText(const Font& font, std::string_view text,
                   core::vec2 position,
                   const core::vec4& color = core::vec4{1, 1, 1, 1});

    /// Flush whatever remains. Must be called before the frame ends.
    void end();

    /// Draw calls issued since the last begin() — the batching payoff, made
    /// visible so a demo can show quads-vs-draws.
    std::size_t drawCallCount() const { return drawCallCount_; }
    std::size_t quadCount() const { return quadCount_; }

private:
    void flush();
    void appendQuad(const Rect& rect, const Rect& uv, const core::vec4& color,
                    rhi::TextureHandle texture);

    rhi::IDevice& device_;
    rhi::ShaderHandle shader_;
    rhi::PipelineHandle pipeline_;
    rhi::BufferHandle vertexBuffer_;
    rhi::BufferHandle indexBuffer_;
    rhi::BufferHandle uniformBuffer_;
    /// 1x1 white pixel, so solid-colour quads use the same shader path as
    /// textured ones instead of needing a branch.
    rhi::TextureHandle whiteTexture_;

    std::size_t maxQuads_;
    std::vector<Vertex2D> vertices_;
    rhi::TextureHandle currentTexture_;

    std::size_t drawCallCount_ = 0;
    std::size_t quadCount_ = 0;
    bool active_ = false;
};

} // namespace lumina::overlay2d
