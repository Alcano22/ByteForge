#include <Engine/Math/Frustum.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <glm/gtc/matrix_transform.hpp>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

namespace
{
    Frustum MakePerspective()
    {
        const glm::mat4 projection = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 100.0f);
        const glm::mat4 view = glm::lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        return Frustum::FromViewProjection(projection * view);
    }

    AABB UnitBoxAt(const glm::vec3& center)
    {
        return { .Min = center - glm::vec3(0.5f), .Max = center + glm::vec3(0.5f) };
    }
}

TEST_CASE("Boxes in front of the camera are inside the frustum", "[renderer][frustum]")
{
    const Frustum frustum = MakePerspective();
    CHECK(frustum.Intersects(UnitBoxAt({ 0.0f, 0.0f, -5.0f })));
    CHECK(frustum.Intersects(UnitBoxAt({ 3.0f, -3.0f, -5.0f })));
}

TEST_CASE("Boxes behind, beside and beyond the camera are culled", "[renderer][frustum]")
{
    const Frustum frustum = MakePerspective();
    CHECK_FALSE(frustum.Intersects(UnitBoxAt({ 0.0f, 0.0f, 5.0f })));
    CHECK_FALSE(frustum.Intersects(UnitBoxAt({ 20.0f, 0.0f, -5.0f })));
    CHECK_FALSE(frustum.Intersects(UnitBoxAt({ 0.0f, -20.0f, -5.0f })));
    CHECK_FALSE(frustum.Intersects(UnitBoxAt({ 0.0f, 0.0f, -200.0f })));
}

TEST_CASE("Boxes crossing a frustum plane are kept", "[renderer][frustum]")
{
    const Frustum frustum = MakePerspective();
    CHECK(frustum.Intersects(UnitBoxAt({ 5.0f, 0.0f, -5.0f })));
    CHECK(frustum.Intersects(UnitBoxAt({ 0.0f, 0.0f, 0.0f })));
}

TEST_CASE("Orthographic frusta are boxes", "[renderer][frustum]")
{
    const glm::mat4 projection = glm::ortho(-10.0f, 10.0f, -10.0f, 10.0f, 0.1f, 50.0f);
    const Frustum frustum = Frustum::FromViewProjection(projection);

    CHECK(frustum.Intersects(UnitBoxAt({ 9.0f, -9.0f, -40.0f })));
    CHECK_FALSE(frustum.Intersects(UnitBoxAt({ 11.0f, 0.0f, -10.0f })));
    CHECK_FALSE(frustum.Intersects(UnitBoxAt({ 0.0f, 0.0f, -60.0f })));
}

TEST_CASE("Transformed bounds enclose the rotated and moved box", "[renderer][frustum]")
{
    constexpr AABB box{ .Min = { -1.0f, -0.5f, -0.25f }, .Max = { 1.0f, 0.5f, 0.25f } };

    const glm::mat4 turned = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f)) *
                             glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const AABB world = TransformBounds(box, turned);

    CHECK_THAT(world.Min.x, WithinAbs(9.75, 1e-5));
    CHECK_THAT(world.Max.x, WithinAbs(10.25, 1e-5));
    CHECK_THAT(world.Min.z, WithinAbs(-1.0, 1e-5));
    CHECK_THAT(world.Max.z, WithinAbs(1.0, 1e-5));

    const AABB scaled = TransformBounds(box, glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, -3.0f, 1.0f)));
    CHECK_THAT(scaled.Min.y, WithinAbs(-1.5, 1e-5));
    CHECK_THAT(scaled.Max.y, WithinAbs(1.5, 1e-5));
}
