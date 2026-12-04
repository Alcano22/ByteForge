#include "TestUtilities.h"

#include <Engine/Core/Error.h>
#include <Engine/Renderer/MeshTangents.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <vector>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

namespace
{
    std::vector<MeshVertex> Quad(const bool mirrorU)
    {
        constexpr glm::vec3 up{ 0.0f, 1.0f, 0.0f };
        const f32 left = mirrorU ? 1.0f : 0.0f;
        const f32 right = 1.0f - left;

        return {
            { .Position = { -1.0f, 0.0f,  1.0f }, .Normal = up, .TexCoord = { left,  1.0f } },
            { .Position = {  1.0f, 0.0f,  1.0f }, .Normal = up, .TexCoord = { right, 1.0f } },
            { .Position = {  1.0f, 0.0f, -1.0f }, .Normal = up, .TexCoord = { right, 0.0f } },
            { .Position = { -1.0f, 0.0f, -1.0f }, .Normal = up, .TexCoord = { left,  0.0f } }
        };
    }

    void CheckNear(const glm::vec3& actual, const glm::vec3& expected)
    {
        CHECK_THAT(actual.x, WithinAbs(expected.x, 1e-4));
        CHECK_THAT(actual.y, WithinAbs(expected.y, 1e-4));
        CHECK_THAT(actual.z, WithinAbs(expected.z, 1e-4));
    }
}

TEST_CASE("Tangents follow +U and the bitangent points up the texture", "[renderer][tangents]")
{
    std::vector<MeshVertex> vertices = Quad(false);
    std::vector<u32> indices{ 0, 1, 2, 2, 3, 0 };

    GenerateTangents(vertices, indices);

    CHECK(vertices.size() == 4);
    CHECK(indices.size() == 6);
    for (const MeshVertex& vertex : vertices)
    {
        CheckNear(glm::vec3(vertex.Tangent), { 1.0f, 0.0f, 0.0f });
        CHECK(vertex.Tangent.w == 1.0f);
        CheckNear(glm::cross(vertex.Normal, glm::vec3(vertex.Tangent)) * vertex.Tangent.w, { 0.0f, 0.0f, -1.0f });
    }
}

TEST_CASE("Mirrored UVs flip the tangent sign", "[renderer][tangents]")
{
    std::vector<MeshVertex> vertices = Quad(true);
    std::vector<u32> indices{ 0, 1, 2, 2, 3, 0 };

    GenerateTangents(vertices, indices);

    for (const MeshVertex& vertex : vertices)
    {
        CheckNear(glm::vec3(vertex.Tangent), { -1.0f, 0.0f, 0.0f });
        CHECK(vertex.Tangent.w == -1.0f);
    }
}

TEST_CASE("Meshes without UVs still get usable tangents", "[renderer][tangents]")
{
    std::vector<MeshVertex> vertices = Quad(false);
    for (MeshVertex& vertex : vertices)
        vertex.TexCoord = glm::vec2(0.0f);
    std::vector<u32> indices{ 0, 1, 2, 2, 3, 0 };

    GenerateTangents(vertices, indices);

    for (const MeshVertex& vertex : vertices)
    {
        const glm::vec3 tangent(vertex.Tangent);
        CHECK_THAT(glm::length(tangent), WithinAbs(1.0, 1e-4));
        CHECK_THAT(glm::dot(tangent, vertex.Normal), WithinAbs(0.0, 1e-4));
    }
}

TEST_CASE("Tangent generation rejects index lists that are not triangles", "[renderer][tangents]")
{
    std::vector<MeshVertex> vertices = Quad(false);
    std::vector<u32> indices{ 0, 1 };
    CHECK_THROWS_AS(GenerateTangents(vertices, indices), LogicError);
}
