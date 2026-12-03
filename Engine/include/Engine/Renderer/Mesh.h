#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Buffer.h"
#include "Engine/Renderer/MeshVertex.h"

#include <cstdint>
#include <span>
#include <utility>

namespace ByteForge
{
    class BYTEFORGE_API Mesh
    {
    public:
        Mesh(Ref<VertexBuffer> vertexBuffer, const u32 vertexCount)
            : m_VertexBuffer(std::move(vertexBuffer)), m_VertexCount(vertexCount) {}

        Mesh(Ref<VertexBuffer> vertexBuffer, Ref<IndexBuffer> indexBuffer)
            : m_VertexBuffer(std::move(vertexBuffer)), m_IndexBuffer(std::move(indexBuffer)) {}

        [[nodiscard]] const Ref<VertexBuffer>& GetVertexBuffer() const { return m_VertexBuffer; }
        [[nodiscard]] u32 GetVertexCount() const { return m_VertexCount; }

        [[nodiscard]] const Ref<IndexBuffer>& GetIndexBuffer() const { return m_IndexBuffer; }
        [[nodiscard]] bool HasIndexBuffer() const { return m_IndexBuffer != nullptr; }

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
        glm::vec3 m_BoundsMin{ 0.0f };
        glm::vec3 m_BoundsMax{ 0.0f };
    };

    [[nodiscard]] BYTEFORGE_API Ref<Mesh> CreateMesh(std::span<const MeshVertex> vertices,
                                                     std::span<const u32> indices);
}
