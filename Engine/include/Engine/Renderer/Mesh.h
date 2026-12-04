#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Buffer.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Submesh.h"

#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace ByteForge
{
    class BYTEFORGE_API Mesh
    {
    public:
        Mesh(Ref<VertexBuffer> vertexBuffer, const u32 vertexCount)
            : m_VertexBuffer(std::move(vertexBuffer)), m_VertexCount(vertexCount),
              m_Submeshes{ Submesh{ .First = 0, .Count = vertexCount } } {}

        Mesh(Ref<VertexBuffer> vertexBuffer, Ref<IndexBuffer> indexBuffer)
            : m_VertexBuffer(std::move(vertexBuffer)), m_IndexBuffer(std::move(indexBuffer)),
              m_Submeshes{ Submesh{ .First = 0, .Count = m_IndexBuffer ? m_IndexBuffer->GetCount() : 0 } } {}

        [[nodiscard]] const Ref<VertexBuffer>& GetVertexBuffer() const { return m_VertexBuffer; }
        [[nodiscard]] u32 GetVertexCount() const { return m_VertexCount; }

        [[nodiscard]] const Ref<IndexBuffer>& GetIndexBuffer() const { return m_IndexBuffer; }
        [[nodiscard]] bool HasIndexBuffer() const { return m_IndexBuffer != nullptr; }

        [[nodiscard]] std::span<const Submesh> GetSubmeshes() const { return m_Submeshes; }
        void SetSubmeshes(std::vector<Submesh> submeshes);

        [[nodiscard]] const glm::vec3& GetBoundsMin() const { return m_BoundsMin; }
        [[nodiscard]] const glm::vec3& GetBoundsMax() const { return m_BoundsMax; }
        void SetBounds(const glm::vec3& min, const glm::vec3& max)
        {
            m_BoundsMin = min;
            m_BoundsMax = max;
        }

    private:
        Ref<VertexBuffer> m_VertexBuffer;
        Ref<IndexBuffer> m_IndexBuffer;
        u32 m_VertexCount = 0;
        std::vector<Submesh> m_Submeshes;
        glm::vec3 m_BoundsMin{ 0.0f };
        glm::vec3 m_BoundsMax{ 0.0f };
    };

    [[nodiscard]] BYTEFORGE_API Ref<Mesh> CreateMesh(std::span<const MeshVertex> vertices,
                                                     std::span<const u32> indices,
                                                     std::span<const Submesh> submeshes = {});
}
