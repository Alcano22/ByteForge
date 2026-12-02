#include <Engine/Scene/Components/TilemapComponent.h>
#include <Engine/Scene/TilemapCollision.h>
#include <Engine/Scene/TilemapEditing.h>

#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace ByteForge;

namespace
{
    const TileRef Wall{ UUID(100), 1 };
    const TileRef Decor{ UUID(100), 2 };

    bool Collides(const TileRef& tile) { return tile == Wall; }

    std::vector<CellRect> Merge(const TilemapComponent& tilemap) { return MergeCollidingCells(tilemap, Collides); }

    usize CoveredCells(const std::vector<CellRect>& rects)
    {
        usize cells = 0;
        for (const CellRect& rect : rects)
            cells += static_cast<usize>(rect.Size.x) * static_cast<usize>(rect.Size.y);
        return cells;
    }

    void Fill(TilemapComponent& tilemap, const TileRef& tile, const glm::ivec2 a, const glm::ivec2 b)
    {
        TilemapEditing::FillRect(tilemap, TilePattern::Single(tile), a, b);
    }
}

TEST_CASE("An empty tilemap has no collision", "[scene][tilemap]")
{
    CHECK(Merge(TilemapComponent{}).empty());
}

TEST_CASE("A row across several chunks becomes one box", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    Fill(tilemap, Wall, { -20, 0 }, { 19, 0 });

    CHECK(Merge(tilemap) == std::vector{ CellRect{ { -20, 0 }, { 40, 1 } } });
}

TEST_CASE("A block across chunk corners becomes one box", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    Fill(tilemap, Wall, { -4, -4 }, { 15, 15 });

    CHECK(Merge(tilemap) == std::vector{ CellRect{ { -4, -4 }, { 20, 20 } } });
}

TEST_CASE("Merged boxes cover every colliding cell exactly once", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    Fill(tilemap, Wall, { 0, 0 }, { 30, 0 });
    Fill(tilemap, Wall, { 0, 1 }, { 0, 20 });
    Fill(tilemap, Wall, { 10, 10 }, { 12, 25 });

    const std::vector<CellRect> rects = Merge(tilemap);
    CHECK(CoveredCells(rects) == tilemap.GetTileCount());
    CHECK(rects.size() <= 4);

    std::vector<glm::ivec2> cells;
    for (const CellRect& rect : rects)
    {
        for (i32 y = 0; y < rect.Size.y; ++y)
        {
            for (i32 x = 0; x < rect.Size.x; ++x)
                cells.push_back(rect.Min + glm::ivec2(x, y));
        }
    }
    for (const glm::ivec2 cell : cells)
        CHECK(tilemap.GetTile(cell) == Wall);
}

TEST_CASE("Tiles without collision split the boxes", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    Fill(tilemap, Wall, { 0, 0 }, { 9, 0 });
    tilemap.SetTile({ 5, 0 }, Decor);

    const std::vector<CellRect> rects = Merge(tilemap);
    CHECK(rects.size() == 2);
    CHECK(CoveredCells(rects) == 9);
}

TEST_CASE("Only real changes move the tilemap revision", "[scene][tilemap]")
{
    TilemapComponent tilemap;
    const u64 empty = tilemap.GetRevision();

    tilemap.SetTile({ 0, 0 }, Wall);
    const u64 painted = tilemap.GetRevision();
    CHECK(painted != empty);

    tilemap.SetTile({ 0, 0 }, Wall);
    tilemap.EraseTile({ 5, 5 });
    CHECK(tilemap.GetRevision() == painted);

    tilemap.EraseTile({ 0, 0 });
    CHECK(tilemap.GetRevision() != painted);
}
