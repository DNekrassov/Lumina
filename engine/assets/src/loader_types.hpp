#pragma once

#include "lumina/core/math/math.hpp"
#include "lumina/renderer/mesh.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Internal (src-only) header: the CPU-side payloads produced by the loaders on
// the worker thread and consumed by ResourceManager on the main thread.
//
// THREADING CONTRACT: everything here is plain owned CPU data. Nothing in this
// header may reference the device, a SlotMap, or any GPU handle — those belong
// exclusively to the main thread.

namespace lumina::assets {

/// Decoded image pixels, always expanded to RGBA8 so the upload path has a
/// single format to handle.
struct ImageData {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels; ///< width * height * 4 bytes
};

/// Decoded geometry for one mesh primitive. Indices are kept 32-bit here and
/// narrowed at upload time when the mesh is small enough.
struct MeshData {
    std::vector<renderer::Vertex> vertices;
    std::vector<std::uint32_t> indices;
};

/// Decoded surface parameters for one primitive.
struct MaterialData {
    core::vec3 baseColor{1.0f, 1.0f, 1.0f};
    core::vec3 specularColor{0.04f, 0.04f, 0.04f};
    float shininess = 32.0f;
    std::optional<ImageData> baseColorImage; ///< nullopt => use a white fallback
};

/// A fully decoded model, CPU-side.
struct ModelData {
    std::vector<std::pair<MeshData, MaterialData>> parts;
    core::vec3 boundsMin{0.0f, 0.0f, 0.0f};
    core::vec3 boundsMax{0.0f, 0.0f, 0.0f};
};

} // namespace lumina::assets
