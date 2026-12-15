#include "Engine/Renderer/MeshPrimitives.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/MeshTangents.h"

#include <glm/gtc/constants.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ByteForge::MeshPrimitives
{
    namespace
    {
        struct CubeFace
        {
            glm::vec3 Normal;
            glm::vec3 U;
            glm::vec3 V;
        };

        constexpr std::array<CubeFace, 6> CubeFaces{{
            { {  1.0f,  0.0f,  0.0f }, {  0.0f, 0.0f, -1.0f }, { 0.0f, 1.0f,  0.0f } },
            { { -1.0f,  0.0f,  0.0f }, {  0.0f, 0.0f,  1.0f }, { 0.0f, 1.0f,  0.0f } },
            { {  0.0f,  1.0f,  0.0f }, {  1.0f, 0.0f,  0.0f }, { 0.0f, 0.0f, -1.0f } },
            { {  0.0f, -1.0f,  0.0f }, {  1.0f, 0.0f,  0.0f }, { 0.0f, 0.0f,  1.0f } },
            { {  0.0f,  0.0f,  1.0f }, {  1.0f, 0.0f,  0.0f }, { 0.0f, 1.0f,  0.0f } },
            { {  0.0f,  0.0f, -1.0f }, { -1.0f, 0.0f,  0.0f }, { 0.0f, 1.0f,  0.0f } }
        }};

        constexpr std::array<glm::vec2, 4> FaceCorners{{
            { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f }
        }};

        constexpr std::array<u32, 6> FaceIndices{ 0, 1, 2, 2, 3, 0 };
    }

    Ref<Mesh> CreateCube(const f32 size)
    {
        if (size <= 0.0f)
            throw LogicError("MeshPrimitives::CreateCube: the size must be greater than zero");

        const f32 half = size * 0.5f;

        std::vector<MeshVertex> vertices;
        vertices.reserve(CubeFaces.size() * FaceCorners.size());

        std::vector<u32> indices;
        indices.reserve(CubeFaces.size() * FaceIndices.size());

        for (const CubeFace& face : CubeFaces)
        {
            const auto first = static_cast<u32>(vertices.size());

            for (const glm::vec2& corner : FaceCorners)
            {
                vertices.push_back({
                    .Position = (face.Normal + face.U * corner.x + face.V * corner.y) * half,
                    .Normal   = face.Normal,
                    .TexCoord = { corner.x * 0.5f + 0.5f, 0.5f - corner.y * 0.5f }
                });
            }

            for (const u32 index : FaceIndices)
                indices.push_back(first + index);
        }

        GenerateTangents(vertices, indices);
        return CreateMesh(vertices, indices);
    }

    Ref<Mesh> CreateSphere(const f32 diameter, const u32 rings, const u32 sectors)
    {
        if (diameter <= 0.0f)
            throw LogicError("MeshPrimitives::CreateSphere: the diameter must be greater than zero");
        if (rings < 2 || sectors < 3)
            throw LogicError("MeshPrimitives::CreateSphere: a sphere needs at least 2 rings and 3 sectors");

        const f32 radius = diameter * 0.5f;
        const u32 stride = sectors + 1;

        std::vector<MeshVertex> vertices;
        vertices.reserve(static_cast<usize>(rings + 1) * stride);

        for (u32 ring = 0; ring <= rings; ++ring)
        {
            const f32 v = static_cast<f32>(ring) / static_cast<f32>(rings);
            const f32 polar = glm::pi<f32>() * v;

            for (u32 sector = 0; sector <= sectors; ++sector)
            {
                const f32 u = static_cast<f32>(sector) / static_cast<f32>(sectors);
                const f32 azimuth = glm::two_pi<f32>() * u;
                const glm::vec3 normal{ std::sin(polar) * std::sin(azimuth), std::cos(polar),
                                        std::sin(polar) * std::cos(azimuth) };

                vertices.push_back({ .Position = normal * radius, .Normal = normal, .TexCoord = { u, v } });
            }
        }

        std::vector<u32> indices;
        indices.reserve(static_cast<usize>(rings) * sectors * 6);

        for (u32 ring = 0; ring < rings; ++ring)
        {
            for (u32 sector = 0; sector < sectors; ++sector)
            {
                const u32 top = ring * stride + sector;
                const u32 bottom = top + stride;
                indices.insert(indices.end(), { top, bottom, top + 1, top + 1, bottom, bottom + 1 });
            }
        }

        GenerateTangents(vertices, indices);
        return CreateMesh(vertices, indices);
    }

    Ref<Mesh> CreatePlane(const f32 size)
    {
        if (size <= 0.0f)
            throw LogicError("MeshPrimitives::CreatePlane: the size must be greater than zero");

        const f32 half = size * 0.5f;
        constexpr glm::vec3 up{ 0.0f, 1.0f, 0.0f };

        std::vector<MeshVertex> vertices{
                { .Position = { -half, 0.0f,  half }, .Normal = up, .TexCoord = { 0.0f, 1.0f } },
                { .Position = {  half, 0.0f,  half }, .Normal = up, .TexCoord = { 1.0f, 1.0f } },
                { .Position = {  half, 0.0f, -half }, .Normal = up, .TexCoord = { 1.0f, 0.0f } },
                { .Position = { -half, 0.0f, -half }, .Normal = up, .TexCoord = { 0.0f, 0.0f } }
        };
        std::vector<u32> indices{ 0, 1, 2, 2, 3, 0 };

        GenerateTangents(vertices, indices);
        return CreateMesh(vertices, indices);
    }

    Ref<Mesh> Create(const PrimitiveShape shape)
    {
        switch (shape)
        {
            case PrimitiveShape::Cube:   return CreateCube();
            case PrimitiveShape::Sphere: return CreateSphere();
            case PrimitiveShape::Plane:  return CreatePlane();
        }

        throw LogicError("MeshPrimitives::Create: unknown shape");
    }

    Ref<Mesh> CreateFullscreenTriangle()
    {
        const std::vector<MeshVertex> vertices{
            { .Position = { -1.0f, -1.0f, 0.0f } },
            { .Position = {  3.0f, -1.0f, 0.0f } },
            { .Position = { -1.0f,  3.0f, 0.0f } }
        };
        const std::vector<u32> indices{ 0, 1, 2 };
        return CreateMesh(vertices, indices);
    }
}
