#include "TestUtilities.h"

#include <Engine/Scene/Components/TilemapComponent.h>
#include <Engine/Scene/TilemapEditing.h>

#include <catch2/catch_test_macros.hpp>

using namespace ByteForge;

namespace
{
    const TileRef Grass{ UUID(100), 1 };
    const TileRef Stone{ UUID(100), 2 };
    const TileRef Water{ UUID(100), 3 };
    const TileRef Sand{ UUID(100), 4 };

    TilePattern MakeBlock()
    {
        return TilePattern{ glm::ivec2(2), { Grass, Stone, Water, Sand }, false };
    }

    TilemapComponent MakeRing()
    {
        TilemapComponent tilemap;
        TilemapEditing::FillRect(tilemap, TilePattern::Single(Stone), { 0, 0 }, { 3, 3 });
        TilemapEditing::FillRect(tilemap, TilePattern::Eraser(), { 1, 1 }, { 2, 2 });
        return tilemap;
    }
}

TEST_CASE("A pattern repeats in every direction from its anchor", "[scene][tilemap]")
{
    const TilePattern pattern = MakeBlock();

    CHECK(pattern.At({ 0, 0 }) == Grass);
    CHECK(pattern.At({ 1, 1 }) == Sand);
    CHECK(pattern.At({ 2, 0 }) == Grass);
    CHECK(pattern.At({ -1, 0 }) == Stone);
    CHECK(pattern.At({ -1, -1 }) == Sand);
}

TEST_CASE("Unset pattern entries leave their cell alone", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    tilemap.SetTile({ 1, 0 }, Water);

    const TilePattern holey{ glm::ivec2(2, 1), { Grass, TileRef{} }, false };
    CHECK(TilemapEditing::Stamp(tilemap, holey, { 0, 0 }, { 0, 0 }));

    CHECK(tilemap.GetTile({ 0, 0 }) == Grass);
    CHECK(tilemap.GetTile({ 1, 0 }) == Water);
}

TEST_CASE("Stamps along a stroke stay aligned to its first cell", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    const TilePattern block = MakeBlock();

    TilemapEditing::Stamp(tilemap, block, { 5, 5 }, { 5, 5 });
    TilemapEditing::Stamp(tilemap, block, { 6, 5 }, { 5, 5 });

    CHECK(tilemap.GetTile({ 5, 5 }) == Grass);
    CHECK(tilemap.GetTile({ 6, 5 }) == Stone);
    CHECK(tilemap.GetTile({ 7, 5 }) == Grass);
    CHECK(tilemap.GetTile({ 7, 6 }) == Water);
}

TEST_CASE("A rectangle fills from its lower left corner whatever the drag direction", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    CHECK(TilemapEditing::FillRect(tilemap, MakeBlock(), { 3, 2 }, { -2, -1 }));

    CHECK(tilemap.GetTileCount() == 24);
    CHECK(tilemap.GetTile({ -2, -1 }) == Grass);
    CHECK(tilemap.GetTile({ -1, 0 }) == Sand);
    CHECK(tilemap.GetTile({ 3, 2 }) == Sand);
    CHECK(tilemap.GetTile({ 3, -1 }) == Stone);
}

TEST_CASE("An eraser rectangle clears every cell in it", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    TilemapEditing::FillRect(tilemap, TilePattern::Single(Grass), { 0, 0 }, { 4, 4 });
    TilemapEditing::FillRect(tilemap, TilePattern::Eraser(), { 1, 1 }, { 3, 3 });

    CHECK(tilemap.GetTileCount() == 16);
    CHECK_FALSE(tilemap.GetTile({ 2, 2 }).IsSet());
}

TEST_CASE("Filling the same tile again changes nothing", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    TilemapEditing::FillRect(tilemap, TilePattern::Single(Grass), { 0, 0 }, { 2, 2 });
    CHECK_FALSE(TilemapEditing::FillRect(tilemap, TilePattern::Single(Grass), { 0, 0 }, { 2, 2 }));
}

TEST_CASE("A flood fill replaces only the connected region", "[scene][tilemap]")
{
    TilemapComponent tilemap = MakeRing();
    tilemap.SetTile({ 10, 10 }, Stone);

    const Result<bool> filled = TilemapEditing::FloodFill(tilemap, TilePattern::Single(Water), { 0, 0 });
    Tests::RequireSuccess(filled);
    CHECK(*filled);

    CHECK(tilemap.GetTile({ 3, 3 }) == Water);
    CHECK(tilemap.GetTile({ 10, 10 }) == Stone);
    CHECK_FALSE(tilemap.GetTile({ 1, 1 }).IsSet());
}

TEST_CASE("A flood fill does not leak through diagonal gaps", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    tilemap.SetTile({ 0, 0 }, Stone);
    tilemap.SetTile({ 1, 1 }, Stone);

    Tests::RequireSuccess(TilemapEditing::FloodFill(tilemap, TilePattern::Single(Water), { 0, 0 }));
    CHECK(tilemap.GetTile({ 1, 1 }) == Stone);
}

TEST_CASE("Flood filling an empty region stays inside the tilemap's bounds", "[scene][tilemap]")
{
    TilemapComponent tilemap = MakeRing();

    Tests::RequireSuccess(TilemapEditing::FloodFill(tilemap, TilePattern::Single(Sand), { 1, 1 }));
    CHECK(tilemap.GetTile({ 2, 2 }) == Sand);
    CHECK(tilemap.GetTileCount() == 16);
}

TEST_CASE("An eraser flood fill on an empty cell changes nothing", "[scene][tilemap]")
{
    TilemapComponent tilemap = MakeRing();

    const Result<bool> erased = TilemapEditing::FloodFill(tilemap, TilePattern::Eraser(), { 1, 1 });
    Tests::RequireSuccess(erased);
    CHECK_FALSE(*erased);
}

TEST_CASE("A flood fill gives up on regions above the limit", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    TilemapEditing::FillRect(tilemap, TilePattern::Single(Grass), { 0, 0 }, { 9, 9 });

    CHECK_FALSE(TilemapEditing::FloodFill(tilemap, TilePattern::Single(Water), { 0, 0 }, 50).has_value());
    CHECK(tilemap.GetTile({ 0, 0 }) == Grass);
}
