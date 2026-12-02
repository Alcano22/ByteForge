#include "Engine/Scene/TilemapEditing.h"

#include <algorithm>
#include <array>
#include <unordered_set>

namespace ByteForge
{
    namespace
    {
        i32 PositiveMod(const i32 value, const i32 modulus)
        {
            const i32 rest = value % modulus;
            return rest < 0 ? rest + modulus : rest;
        }

        bool WriteCell(TilemapComponent& tilemap, const glm::ivec2 cell, const TileRef& tile)
        {
            if (tilemap.GetTile(cell) == tile)
                return false;

            tilemap.SetTile(cell, tile);
            return true;
        }

        bool WriteFromPattern(TilemapComponent& tilemap, const TilePattern& pattern,
                              const glm::ivec2 cell, const glm::ivec2 anchor)
        {
            const std::optional<TileRef> tile = pattern.At(cell - anchor);
            return tile && WriteCell(tilemap, cell, *tile);
        }
    }

    std::optional<TileRef> TilePattern::At(const glm::ivec2 offset) const
    {
        if (Erases)
            return TileRef{};

        if (Size.x <= 0 || Size.y <= 0 || Tiles.size() != static_cast<usize>(Size.x) * static_cast<usize>(Size.y))
            return std::nullopt;

        const usize index = static_cast<usize>(PositiveMod(offset.y, Size.y)) * static_cast<usize>(Size.x)
                          + static_cast<usize>(PositiveMod(offset.x, Size.x));

        const TileRef& tile = Tiles[index];
        return tile.IsSet() ? std::optional<TileRef>(tile) : std::nullopt;
    }

    namespace TilemapEditing
    {
        bool Stamp(TilemapComponent& tilemap, const TilePattern& pattern, const glm::ivec2 at, const glm::ivec2 anchor)
        {
            bool changed = false;
            for (i32 y = 0; y < pattern.Size.y; ++y)
            {
                for (i32 x = 0; x < pattern.Size.x; ++x)
                {
                    if (WriteFromPattern(tilemap, pattern, at + glm::ivec2(x, y), anchor))
                        changed = true;
                }
            }
            return changed;
        }

        bool FillRect(TilemapComponent& tilemap, const TilePattern& pattern, const glm::ivec2 a, const glm::ivec2 b)
        {
            const glm::ivec2 min = glm::min(a, b);
            const glm::ivec2 max = glm::max(a, b);

            bool changed = false;
            for (i32 y = min.y; y <= max.y; ++y)
            {
                for (i32 x = min.x; x <= max.x; ++x)
                {
                    if (WriteFromPattern(tilemap, pattern, { x, y }, min))
                        changed = true;
                }
            }
            return changed;
        }

        Result<bool> FloodFill(TilemapComponent& tilemap, const TilePattern& pattern,
                               const glm::ivec2 start, const usize maxCells)
        {
            const TileRef target = tilemap.GetTile(start);
            if (pattern.Erases && !target.IsSet())
                return false;

            CellBounds limit = tilemap.GetBounds().value_or(CellBounds{ start, start + 1 });
            limit.Min = glm::min(limit.Min, start);
            limit.Max = glm::max(limit.Max, start + 1);

            static constexpr std::array Neighbours{ glm::ivec2(1, 0), glm::ivec2(-1, 0),
                                                    glm::ivec2(0, 1), glm::ivec2(0, -1) };

            std::vector<glm::ivec2> region;
            std::vector<glm::ivec2> pending{ start };
            std::unordered_set<glm::ivec2, CellHash> visited{ start };

            while (!pending.empty())
            {
                const glm::ivec2 cell = pending.back();
                pending.pop_back();

                region.push_back(cell);
                if (region.size() > maxCells)
                    return Unexpected("the region has more than {} cells", maxCells);

                for (const glm::ivec2 step : Neighbours)
                {
                    const glm::ivec2 next = cell + step;
                    if (next.x < limit.Min.x || next.y < limit.Min.y || next.x >= limit.Max.x || next.y >= limit.Max.y)
                        continue;
                    if (tilemap.GetTile(next) != target || !visited.insert(next).second)
                        continue;

                    pending.push_back(next);
                }
            }

            bool changed = false;
            for (const glm::ivec2 cell : region)
            {
                if (WriteFromPattern(tilemap, pattern, cell, start))
                    changed = true;
            }
            return changed;
        }
    }
}
