#include "Engine/Renderer/MeshTangents.h"

extern "C"
{
#include <mikktspace.h>
}

#include <array>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace ByteForge
{
    namespace
    {
        std::vector<MeshVertex>& Corners(const SMikkTSpaceContext* ctx)
        {
            return *static_cast<std::vector<MeshVertex>*>(ctx->m_pUserData);
        }

        MeshVertex& Corner(const SMikkTSpaceContext* ctx, const i32 face, const i32 corner)
        {
            return Corners(ctx)[static_cast<usize>(face) * 3 + static_cast<usize>(corner)];
        }

        glm::vec3 AnyPerpendicular(const glm::vec3& normal)
        {
            const glm::vec3 axis = std::abs(normal.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 perpendicular = glm::cross(axis, normal);
            const f32 length = glm::length(perpendicular);
            return length > 1e-6f ? perpendicular / length : glm::vec3(1.0f, 0.0f, 0.0f);
        }

        bool IsUsable(const glm::vec4& tangent)
        {
            const glm::vec3 direction(tangent);
            return std::isfinite(direction.x) && std::isfinite(direction.y) && std::isfinite(direction.z) &&
                   glm::dot(direction, direction) > 1e-12f;
        }

        struct VertexKey
        {
            std::array<u32, sizeof(MeshVertex) / sizeof(u32)> Bits{};

            bool operator==(const VertexKey&) const = default;
        };

        struct VertexKeyHash
        {
            usize operator()(const VertexKey& key) const noexcept
            {
                u64 hash = 0xcbf29ce484222325ull;
                for (const u32 word : key.Bits)
                {
                    hash ^= word;
                    hash *= 0x100000001b3ull;
                }
                return static_cast<usize>(hash);
            }
        };

        VertexKey MakeKey(const MeshVertex& vertex)
        {
            VertexKey key;
            std::memcpy(key.Bits.data(), &vertex, sizeof(MeshVertex));
            return key;
        }
    }

    void GenerateTangents(std::vector<MeshVertex>& vertices, std::vector<u32>& indices)
    {
        if (indices.size() % 3 != 0)
            throw LogicError("GenerateTangents: {} indices are not a list of triangles", indices.size());

        if (indices.empty()) return;

        std::vector<MeshVertex> corners;
        corners.reserve(indices.size());
        for (const u32 index : indices)
            corners.push_back(vertices.at(index));

        SMikkTSpaceInterface callbacks{};
        callbacks.m_getNumFaces = [](const SMikkTSpaceContext* ctx)
        {
            return static_cast<int>(Corners(ctx).size() / 3);
        };
        callbacks.m_getNumVerticesOfFace = [](const SMikkTSpaceContext*, const int)
        {
            return 3;
        };
        callbacks.m_getPosition = [](const SMikkTSpaceContext* ctx, float out[], const int face, const int corner)
        {
            const glm::vec3& position = Corner(ctx, face, corner).Position;
            out[0] = position.x;
            out[1] = position.y;
            out[2] = position.z;
        };
        callbacks.m_getNormal = [](const SMikkTSpaceContext* ctx, float out[], const int face, const int corner)
        {
            const glm::vec3& normal = Corner(ctx, face, corner).Normal;
            out[0] = normal.x;
            out[1] = normal.y;
            out[2] = normal.z;
        };
        callbacks.m_getTexCoord = [](const SMikkTSpaceContext* ctx, float out[], const int face, const int corner)
        {
            const glm::vec2& uv = Corner(ctx, face, corner).TexCoord;
            out[0] = uv.x;
            out[1] = 1.0f - uv.y;
        };
        callbacks.m_setTSpaceBasic = [](const SMikkTSpaceContext* ctx, const float tangent[], const float sign,
                                        const int face, const int corner)
        {
            Corner(ctx, face, corner).Tangent = glm::vec4(tangent[0], tangent[1], tangent[2], sign < 0.0f ? -1.0f : 1.0f);
        };

        SMikkTSpaceContext context{};
        context.m_pInterface = &callbacks;
        context.m_pUserData = &corners;
        genTangSpaceDefault(&context);

        for (MeshVertex& corner : corners)
        {
            if (!IsUsable(corner.Tangent))
                corner.Tangent = glm::vec4(AnyPerpendicular(corner.Normal), 1.0f);
        }

        std::unordered_map<VertexKey, u32, VertexKeyHash> lookup;
        lookup.reserve(corners.size());

        vertices.clear();
        indices.clear();
        for (const MeshVertex& corner : corners)
        {
            const auto [it, inserted] = lookup.try_emplace(MakeKey(corner), static_cast<u32>(vertices.size()));
            if (inserted)
                vertices.push_back(corner);
            indices.push_back(it->second);
        }
    }
}
