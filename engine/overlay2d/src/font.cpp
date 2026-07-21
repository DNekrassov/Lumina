#include "lumina/overlay2d/font.hpp"

#include "lumina/core/log.hpp"
#include "lumina/rhi/device.hpp"

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include <cstdint>
#include <fstream>
#include <vector>

namespace lumina::overlay2d {

namespace {

constexpr int kAtlasSize = 512;
/// Oversampling trades atlas space for noticeably cleaner small text: the glyph
/// is rasterised at higher resolution and filtered down when sampled.
constexpr int kOversample = 2;

std::vector<std::uint8_t> readBinaryFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        return {};
    }
    const auto size = in.tellg();
    in.seekg(0);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(bytes.data()), size);
    return bytes;
}

} // namespace

std::optional<Font> Font::loadFromFile(rhi::IDevice& device,
                                       const std::string& path,
                                       float pixelHeight) {
    const std::vector<std::uint8_t> ttf = readBinaryFile(path);
    if (ttf.empty()) {
        LUM_LOG_ERROR("font: cannot read {}", path);
        return std::nullopt;
    }

    // stb_truetype writes coverage into a single-channel bitmap.
    std::vector<std::uint8_t> coverage(
        static_cast<std::size_t>(kAtlasSize) * kAtlasSize, 0);
    std::vector<stbtt_packedchar> packed(kCharCount);

    stbtt_pack_context context{};
    if (stbtt_PackBegin(&context, coverage.data(), kAtlasSize, kAtlasSize, 0, 1,
                        nullptr) == 0) {
        LUM_LOG_ERROR("font: stbtt_PackBegin failed for {}", path);
        return std::nullopt;
    }
    stbtt_PackSetOversampling(&context, kOversample, kOversample);
    if (stbtt_PackFontRange(&context, ttf.data(), 0, pixelHeight, kFirstChar,
                            kCharCount, packed.data()) == 0) {
        // Returns 0 when the glyphs did not fit the atlas.
        stbtt_PackEnd(&context);
        LUM_LOG_ERROR("font: glyphs do not fit a {}x{} atlas at {} px",
                      kAtlasSize, kAtlasSize, pixelHeight);
        return std::nullopt;
    }
    stbtt_PackEnd(&context);

    Font font;
    font.glyphs_.resize(kCharCount);

    const float invAtlas = 1.0f / static_cast<float>(kAtlasSize);
    for (int i = 0; i < kCharCount; ++i) {
        // GetPackedQuad computes the on-screen quad for a cursor at the origin,
        // which is exactly the offset/size/advance we want to cache.
        float cursorX = 0.0f;
        float cursorY = 0.0f;
        stbtt_aligned_quad quad;
        stbtt_GetPackedQuad(packed.data(), kAtlasSize, kAtlasSize, i, &cursorX,
                            &cursorY, &quad, /*align_to_integer*/ 0);

        Glyph& glyph = font.glyphs_[static_cast<std::size_t>(i)];
        glyph.uvMin = {quad.s0, quad.t0};
        glyph.uvMax = {quad.s1, quad.t1};
        glyph.offset = {quad.x0, quad.y0}; // relative to the baseline
        glyph.size = {quad.x1 - quad.x0, quad.y1 - quad.y0};
        glyph.advance = cursorX; // GetPackedQuad advanced the cursor for us
    }
    (void)invAtlas;

    // Vertical metrics, scaled to the requested pixel height.
    stbtt_fontinfo info{};
    if (stbtt_InitFont(&info, ttf.data(),
                       stbtt_GetFontOffsetForIndex(ttf.data(), 0)) != 0) {
        int ascent = 0;
        int descent = 0;
        int lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        const float scale = stbtt_ScaleForPixelHeight(&info, pixelHeight);
        font.ascent_ = static_cast<float>(ascent) * scale;
        font.lineHeight_ =
            static_cast<float>(ascent - descent + lineGap) * scale;
    } else {
        font.ascent_ = pixelHeight;
        font.lineHeight_ = pixelHeight * 1.2f;
    }

    // Expand coverage to RGBA8: white, with coverage as alpha. This is what
    // lets glyphs be ordinary textured quads sharing the sprite shader.
    std::vector<std::uint8_t> rgba(coverage.size() * 4);
    for (std::size_t i = 0; i < coverage.size(); ++i) {
        rgba[i * 4 + 0] = 255;
        rgba[i * 4 + 1] = 255;
        rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = coverage[i];
    }

    rhi::TextureDesc desc;
    desc.width = kAtlasSize;
    desc.height = kAtlasSize;
    desc.format = rhi::TextureFormat::RGBA8;
    desc.data = rgba.data();
    desc.filter = rhi::TextureFilter::Linear;
    // Clamp: sampling past a glyph's edge must not wrap in a neighbour.
    desc.wrap = rhi::TextureWrap::ClampToEdge;
    font.atlas_ = device.createTexture(desc);

    LUM_LOG_INFO("font loaded: {} at {} px (line height {:.1f})", path,
                 pixelHeight, font.lineHeight_);
    return font;
}

const Glyph* Font::glyph(char c) const {
    const int index = static_cast<int>(static_cast<unsigned char>(c)) - kFirstChar;
    if (index < 0 || index >= static_cast<int>(glyphs_.size())) {
        return nullptr;
    }
    return &glyphs_[static_cast<std::size_t>(index)];
}

core::vec2 Font::measure(std::string_view text) const {
    float width = 0.0f;
    for (char c : text) {
        if (const Glyph* g = glyph(c)) {
            width += g->advance;
        }
    }
    return {width, lineHeight_};
}

void Font::destroy(rhi::IDevice& device) {
    if (atlas_.isValid()) {
        device.destroyTexture(atlas_);
        atlas_ = rhi::TextureHandle::invalid();
    }
}

} // namespace lumina::overlay2d
