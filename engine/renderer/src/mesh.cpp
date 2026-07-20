#include "lumina/renderer/mesh.hpp"

namespace lumina::renderer {

Mesh createMesh(rhi::IDevice& device, std::span<const Vertex> vertices,
                std::span<const std::uint16_t> indices) {
    Mesh mesh;

    rhi::BufferDesc vb;
    vb.size = vertices.size_bytes();
    vb.data = vertices.data();
    vb.usage = rhi::BufferUsage::Static;
    mesh.vertexBuffer = device.createBuffer(vb);

    rhi::BufferDesc ib;
    ib.size = indices.size_bytes();
    ib.data = indices.data();
    ib.usage = rhi::BufferUsage::Static;
    mesh.indexBuffer = device.createBuffer(ib);

    mesh.indexCount = static_cast<std::uint32_t>(indices.size());
    mesh.indexType = rhi::IndexType::UInt16;
    return mesh;
}

void destroyMesh(rhi::IDevice& device, Mesh& mesh) {
    device.destroyBuffer(mesh.indexBuffer);
    device.destroyBuffer(mesh.vertexBuffer);
    mesh = Mesh{};
}

} // namespace lumina::renderer
