#pragma once

#include "lumina/core/math/math.hpp"
#include "lumina/rhi/resources.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lumina::rhi {
class IDevice;
}

namespace lumina::overlay2d {

/// Where one character sits in the atlas, and how to place it on screen.
struct Glyph {
    core::vec2 uvMin;  ///< top-left in atlas UV space
    core::vec2 uvMax;  ///< bottom-right in atlas UV space
    core::vec2 offset; ///< pixel offset from the cursor to the quad's top-left
    core::vec2 size;   ///< quad size in pixels
    float advance = 0; ///< pixels to move the cursor after drawing
};

/// A TrueType font rasterised once into a GPU atlas.
///
/// Glyphs are baked at a fixed pixel height rather than rendered per frame:
/// rasterising outlines is expensive, and a HUD draws the same characters over
/// and over. The result is that drawing text costs exactly what drawing sprites
/// costs — one textured quad per character, all sampling one atlas, so a whole
/// line of text batches into a single draw call.
///
/// The atlas is stored as **RGBA8 with white RGB and coverage in alpha**, even
/// though stb_truetype produces a single-channel bitmap. Expanding it means
/// glyphs are ordinary textured quads and text can share one shader, one
/// pipeline and one batch with sprites. The extra memory (1 MB for a 512x512
/// atlas instead of 256 KB) is irrelevant next to the simplification.
class Font {
public:
    /// Rasterise `path` at `pixelHeight`. Returns nullopt if the file cannot be
    /// read or contains no usable font.
    static std::optional<Font> loadFromFile(rhi::IDevice& device,
                                            const std::string& path,
                                            float pixelHeight);

    /// Metrics for a character, or nullptr if it is outside the baked range.
    const Glyph* glyph(char c) const;

    /// Width and height in pixels of a single line of text.
    core::vec2 measure(std::string_view text) const;

    /// Baseline-to-baseline distance in pixels.
    float lineHeight() const { return lineHeight_; }

    /// Distance from the top of a line down to the baseline — add this to a
    /// top-left draw position to get the baseline the glyph offsets expect.
    float ascent() const { return ascent_; }

    rhi::TextureHandle atlas() const { return atlas_; }

    /// Release the GPU atlas. The font is unusable afterwards.
    void destroy(rhi::IDevice& device);

private:
    /// Printable ASCII. Anything outside this range renders as nothing —
    /// unicode and complex shaping are deliberately out of scope.
    static constexpr int kFirstChar = 32;
    static constexpr int kCharCount = 95; // 32..126 inclusive

    std::vector<Glyph> glyphs_;
    rhi::TextureHandle atlas_;
    float lineHeight_ = 0.0f;
    float ascent_ = 0.0f;
};

} // namespace lumina::overlay2d
