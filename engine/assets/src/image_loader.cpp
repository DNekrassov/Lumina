#include "image_loader.hpp"

#include "lumina/core/log.hpp"

// THE single translation unit that instantiates stb_image. Defining this macro
// anywhere else in the build produces duplicate symbols at link time.
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace lumina::assets {

namespace {

/// Wrap raw stbi output in an ImageData and free stbi's allocation.
std::optional<ImageData> wrap(stbi_uc* raw, int width, int height,
                              const char* what) {
    if (raw == nullptr) {
        LUM_LOG_ERROR("image decode failed ({}): {}", what, stbi_failure_reason());
        return std::nullopt;
    }

    ImageData image;
    image.width = width;
    image.height = height;
    // Always 4 channels: we ask stbi to expand, so the upload path only ever
    // deals with RGBA8.
    const auto byteCount = static_cast<std::size_t>(width) *
                           static_cast<std::size_t>(height) * 4u;
    image.pixels.assign(raw, raw + byteCount);
    stbi_image_free(raw);
    return image;
}

} // namespace

std::optional<ImageData> decodeImageFile(const std::string& path) {
    int width = 0;
    int height = 0;
    int channels = 0;
    // Request 4 channels regardless of what the file holds.
    stbi_uc* raw = stbi_load(path.c_str(), &width, &height, &channels, 4);
    return wrap(raw, width, height, path.c_str());
}

std::optional<ImageData> decodeImageMemory(const std::uint8_t* data,
                                           std::size_t size) {
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* raw = stbi_load_from_memory(data, static_cast<int>(size), &width,
                                         &height, &channels, 4);
    return wrap(raw, width, height, "<embedded>");
}

} // namespace lumina::assets
