#include "Engine/Renderer/Mesh.h"

#include <utility>

namespace ByteForge
{
    Ref<Mesh> CreateMesh(const std::span<const MeshVertex> vertices, const std::span<const u32> indices)
    {
        if (vertices.empty() || indices.empty())
            throw LogicError("CreateMesh: a mesh needs vertices and indices");

        Ref<VertexBuffer> vertexBuffer = VertexBuffer::Create(
            vertices.data(), static_cast<u32>(vertices.size_bytes()));
        vertexBuffer->SetLayout(MeshVertex::GetLayout());

        return MakeRef<Mesh>(std::move(vertexBuffer), IndexBuffer::Create(indices));
    }
}
