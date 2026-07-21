#include "lumina/renderer/mesh.hpp"

#include <algorithm>

namespace lumina::renderer {

namespace {

/// Local-space AABB over a vertex span. Left zero-sized for empty geometry.
void computeBounds(std::span<const Vertex> vertices, core::vec3& outMin,
                   core::vec3& outMax) {
    if (vertices.empty()) {
        outMin = outMax = core::vec3{0.0f, 0.0f, 0.0f};
        return;
    }
    outMin = outMax = vertices[0].position;
    for (const Vertex& v : vertices) {
        outMin.x = std::min(outMin.x, v.position.x);
        outMin.y = std::min(outMin.y, v.position.y);
        outMin.z = std::min(outMin.z, v.position.z);
        outMax.x = std::max(outMax.x, v.position.x);
        outMax.y = std::max(outMax.y, v.position.y);
        outMax.z = std::max(outMax.z, v.position.z);
    }
}

/// Shared body for both index widths — only the IndexType tag differs.
Mesh createMeshImpl(rhi::IDevice& device, std::span<const Vertex> vertices,
                    const void* indexData, std::size_t indexBytes,
                    std::size_t indexCount, rhi::IndexType indexType) {
    Mesh mesh;
    computeBounds(vertices, mesh.boundsMin, mesh.boundsMax);

    rhi::BufferDesc vb;
    vb.size = vertices.size_bytes();
    vb.data = vertices.data();
    vb.usage = rhi::BufferUsage::Static;
    mesh.vertexBuffer = device.createBuffer(vb);

    rhi::BufferDesc ib;
    ib.size = indexBytes;
    ib.data = indexData;
    ib.usage = rhi::BufferUsage::Static;
    mesh.indexBuffer = device.createBuffer(ib);

    mesh.indexCount = static_cast<std::uint32_t>(indexCount);
    mesh.indexType = indexType;
    return mesh;
}

} // namespace

Mesh createMesh(rhi::IDevice& device, std::span<const Vertex> vertices,
                std::span<const std::uint16_t> indices) {
    return createMeshImpl(device, vertices, indices.data(),
                          indices.size_bytes(), indices.size(),
                          rhi::IndexType::UInt16);
}

Mesh createMesh(rhi::IDevice& device, std::span<const Vertex> vertices,
                std::span<const std::uint32_t> indices) {
    return createMeshImpl(device, vertices, indices.data(),
                          indices.size_bytes(), indices.size(),
                          rhi::IndexType::UInt32);
}

void destroyMesh(rhi::IDevice& device, Mesh& mesh) {
    device.destroyBuffer(mesh.indexBuffer);
    device.destroyBuffer(mesh.vertexBuffer);
    mesh = Mesh{};
}

} // namespace lumina::renderer
