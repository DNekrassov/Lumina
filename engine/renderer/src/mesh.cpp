#include "lumina/renderer/mesh.hpp"

namespace lumina::renderer {

namespace {

/// Shared body for both index widths — only the IndexType tag differs.
Mesh createMeshImpl(rhi::IDevice& device, std::span<const Vertex> vertices,
                    const void* indexData, std::size_t indexBytes,
                    std::size_t indexCount, rhi::IndexType indexType) {
    Mesh mesh;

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
