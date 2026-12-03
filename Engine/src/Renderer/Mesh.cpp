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

        auto mesh = MakeRef<Mesh>(std::move(vertexBuffer), IndexBuffer::Create(indices));

        glm::vec3 min = vertices.front().Position;
        glm::vec3 max = min;
        for (const MeshVertex& vertex : vertices)
        {
            min = glm::min(min, vertex.Position);
            max = glm::max(max, vertex.Position);
        }
        mesh->SetBounds(min, max);

        return mesh;
    }
}
