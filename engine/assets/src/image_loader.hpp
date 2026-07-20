#pragma once

#include "loader_types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace lumina::assets {

/// Decode an image file from disk into RGBA8. Runs on the load worker.
std::optional<ImageData> decodeImageFile(const std::string& path);

/// Decode an image already in memory (a glTF buffer view or data URI).
std::optional<ImageData> decodeImageMemory(const std::uint8_t* data,
                                           std::size_t size);

} // namespace lumina::assets
