#include <Engine/Renderer/DispatchSize.h>

#include <catch2/catch_test_macros.hpp>

using namespace ByteForge;

TEST_CASE("Thread counts round up to whole workgroups", "[renderer][compute]")
{
    constexpr std::array<u32, 3> group{ 8, 8, 1 };

    const DispatchSize exact = GroupsForThreads({ 64, 64, 1 }, group);
    CHECK(exact.X == 8);
    CHECK(exact.Y == 8);
    CHECK(exact.Z == 1);

    const DispatchSize partial = GroupsForThreads({ 65, 1, 1 }, group);
    CHECK(partial.X == 9);
    CHECK(partial.Y == 1);

    const DispatchSize none = GroupsForThreads({ 0, 64, 1 }, group);
    CHECK(none.X == 0);

    static_assert(GroupsForThreads({ 256, 1, 1 }, { 64, 1, 1 }).X == 4);
}
