#include "Engine/Renderer/Mesh.h"

#include <utility>

namespace ByteForge
{
    void Mesh::SetSubmeshes(std::vector<Submesh> submeshes)
    {
        const u32 available = HasIndexBuffer() ? m_IndexBuffer->GetCount() : m_VertexCount;

        if (submeshes.empty())
            throw LogicError("Mesh::SetSubmeshes: a mesh needs at least one submesh");

        for (usize i = 0; i < submeshes.size(); ++i)
        {
            const Submesh& submesh = submeshes[i];
            if (submesh.Count == 0 || submesh.First > available || submesh.Count > available - submesh.First)
            {
                throw LogicError("Mesh::SetSubmeshes: submesh {} [{}, +{}) does not fit into {} elements",
                                 i, submesh.First, submesh.Count, available);
            }
        }

        m_Submeshes = std::move(submeshes);
    }

    Ref<Mesh> CreateMesh(const std::span<const MeshVertex> vertices, const std::span<const u32> indices,
                         const std::span<const Submesh> submeshes)
    {
        if (vertices.empty() || indices.empty())
            throw LogicError("CreateMesh: a mesh needs vertices and indices");

        Ref<VertexBuffer> vertexBuffer = VertexBuffer::Create(
            vertices.data(), static_cast<u32>(vertices.size_bytes()));
        vertexBuffer->SetLayout(MeshVertex::GetLayout());

        auto mesh = MakeRef<Mesh>(std::move(vertexBuffer), IndexBuffer::Create(indices));

        if (!submeshes.empty())
            mesh->SetSubmeshes({ submeshes.begin(), submeshes.end() });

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
