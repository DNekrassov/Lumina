#pragma once

#include "loader_types.hpp"

#include <optional>
#include <string>

namespace lumina::assets {

/// Parse a .gltf/.glb file into CPU-side mesh/material data.
///
/// Runs entirely on the load worker: file I/O, JSON parsing, accessor
/// de-interleaving and image decoding all happen here, off the frame loop.
/// Returns nullopt if the file is missing or cannot be parsed.
std::optional<ModelData> loadGltf(const std::string& path);

} // namespace lumina::assets
