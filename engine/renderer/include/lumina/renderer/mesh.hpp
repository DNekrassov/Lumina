#pragma once

#include "lumina/core/math/math.hpp"
#include "lumina/rhi/device.hpp"
#include "lumina/rhi/resources.hpp"

#include <cstdint>
#include <span>

namespace lumina::renderer {

/// The engine's standard vertex format. The standard lit shader expects exactly
/// this layout, at these attribute locations:
///   location 0: vec3 position   location 1: vec3 normal   location 2: vec2 uv
///
/// Normals are per-vertex, which is why a cube still needs 24 vertices rather
/// than 8 — each corner belongs to three faces pointing in three different
/// directions, and a vertex carries exactly one normal (the same reason UVs
/// forced the duplication in M2).
struct Vertex {
    core::vec3 position;
    core::vec3 normal;
    core::vec2 uv;
};

/// Geometry as an engine object: GPU buffers plus what's needed to draw them.
/// A plain value type holding handles — copying it is cheap and copies nothing
/// on the GPU. Ownership is explicit via createMesh/destroyMesh, matching the
/// handle discipline used everywhere else.
struct Mesh {
    rhi::BufferHandle vertexBuffer;
    rhi::BufferHandle indexBuffer;
    std::uint32_t indexCount = 0;
    rhi::IndexType indexType = rhi::IndexType::UInt16;

    /// Local-space (model-space) axis-aligned bounds, computed by createMesh.
    /// Cheap to carry and reused wherever geometry needs a proxy volume: editor
    /// ray-picking now, frustum culling later. Zero-sized for an empty mesh.
    core::vec3 boundsMin{0.0f, 0.0f, 0.0f};
    core::vec3 boundsMax{0.0f, 0.0f, 0.0f};

    core::vec3 boundsCenter() const { return (boundsMin + boundsMax) * 0.5f; }
    /// Radius of the bounding sphere that encloses the local AABB.
    float boundsRadius() const {
        return core::length(boundsMax - boundsMin) * 0.5f;
    }
};

/// Upload vertex/index data and return the resulting mesh.
///
/// 16-bit indices halve index bandwidth and suit hand-built geometry, but cap a
/// primitive at 65536 vertices — real loaded models routinely exceed that, hence
/// the 32-bit overload.
Mesh createMesh(rhi::IDevice& device, std::span<const Vertex> vertices,
                std::span<const std::uint16_t> indices);
Mesh createMesh(rhi::IDevice& device, std::span<const Vertex> vertices,
                std::span<const std::uint32_t> indices);

/// Release a mesh's GPU buffers and reset it to an empty state.
void destroyMesh(rhi::IDevice& device, Mesh& mesh);

} // namespace lumina::renderer
