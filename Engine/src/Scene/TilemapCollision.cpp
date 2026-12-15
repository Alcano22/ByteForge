#include "Engine/Scene/TilemapCollision.h"
#include "Engine/Assets/AssetManager.h"

#include <algorithm>
#include <array>
#include <span>
#include <tuple>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr f32 MinHalfExtent = 0.0005f;

        constexpr u8 FreeCell    = 0;
        constexpr u8 SolidCell   = 1;
        constexpr u8 CoveredCell = 2;

        void MergeChunk(const glm::ivec2 coord, std::array<u8, TilemapChunk::CellCount>& state,
                        std::vector<CellRect>& rects)
        {
            constexpr i32 Size = TilemapChunk::Size;
            const auto at = [&state](const i32 x, const i32 y) -> u8& { return state[static_cast<usize>(y * Size + x)]; };

            for (i32 y = 0; y < Size; ++y)
            {
                for (i32 x = 0; x < Size; ++x)
                {
                    if (at(x, y) != SolidCell) continue;

                    i32 width = 1;
                    while (x + width < Size && at(x + width, y) == SolidCell)
                        ++width;

                    i32 height = 1;
                    while (y + height < Size)
                    {
                        bool solidRow = true;
                        for (i32 dx = 0; dx < width && solidRow; ++dx)
                            solidRow = at(x + dx, y + height) == SolidCell;

                        if (!solidRow) break;
                        ++height;
                    }

                    for (i32 dy = 0; dy < height; ++dy)
                    {
                        for (i32 dx = 0; dx < width; ++dx)
                            at(x + dx, y + dy) = CoveredCell;
                    }

                    rects.push_back({ coord * Size + glm::ivec2(x, y), glm::ivec2(width, height) });
                }
            }
        }

        void JoinAlongX(std::vector<CellRect>& rects)
        {
            std::ranges::sort(rects, [](const CellRect& a, const CellRect& b)
            {
                return std::tie(a.Min.y, a.Size.y, a.Min.x) < std::tie(b.Min.y, b.Size.y, b.Min.x);
            });

            std::vector<CellRect> joined;
            joined.reserve(rects.size());
            for (const CellRect& rect : rects)
            {
                if (!joined.empty())
                {
                    CellRect& last = joined.back();
                    if (last.Min.y == rect.Min.y && last.Size.y == rect.Size.y && last.Min.x + last.Size.x == rect.Min.x)
                    {
                        last.Size.x += rect.Size.x;
                        continue;
                    }
                }
                joined.push_back(rect);
            }
            rects = std::move(joined);
        }

        void JoinAlongY(std::vector<CellRect>& rects)
        {
            std::ranges::sort(rects, [](const CellRect& a, const CellRect& b)
            {
                return std::tie(a.Min.x, a.Size.x, a.Min.y) < std::tie(b.Min.x, b.Size.x, b.Min.y);
            });

            std::vector<CellRect> joined;
            joined.reserve(rects.size());
            for (const CellRect& rect : rects)
            {
                if (!joined.empty())
                {
                    CellRect& last = joined.back();
                    if (last.Min.x == rect.Min.x && last.Size.x == rect.Size.x && last.Min.y + last.Size.y == rect.Min.y)
                    {
                        last.Size.y += rect.Size.y;
                        continue;
                    }
                }
                joined.push_back(rect);
            }
            rects = std::move(joined);
        }
    }

    std::vector<CellRect> MergeCollidingCells(const TilemapComponent& tilemap,
                                              const std::function<bool(const TileRef&)>& collides)
    {
        const std::span<const TileRef> palette = tilemap.GetPalette();
        std::vector<u8> solidValue(palette.size() + 1, FreeCell);
        for (usize i = 0; i < palette.size(); ++i)
            solidValue[i + 1] = collides(palette[i]) ? SolidCell : FreeCell;

        std::vector<CellRect> rects;
        for (const auto& [coord, chunk] : tilemap.GetChunks())
        {
            std::array<u8, TilemapChunk::CellCount> state{};
            for (usize i = 0; i < TilemapChunk::CellCount; ++i)
                state[i] = solidValue[chunk.Cells[i]];

            MergeChunk(coord, state, rects);
        }

        JoinAlongX(rects);
        JoinAlongY(rects);
        return rects;
    }

    bool IsCollidingTile(const TileRef& tile)
    {
        const TileData* data = AssetManager::Load<TilesetAsset>(tile.Tileset)->FindTile(tile.Tile);
        return data != nullptr && data->Collision == TileCollision::Full;
    }

    std::vector<BoxColliderGeometry> GetTilemapColliderBoxes(const TilemapComponent& tilemap, const glm::vec2 scale)
    {
        std::vector<BoxColliderGeometry> boxes;

        for (const CellRect& rect : MergeCollidingCells(tilemap, IsCollidingTile))
        {
            const glm::vec2 a = glm::vec2(rect.Min) * tilemap.CellSize * scale;
            const glm::vec2 b = glm::vec2(rect.Min + rect.Size) * tilemap.CellSize * scale;

            const glm::vec2 half = glm::abs(b - a) * 0.5f;
            if (half.x < MinHalfExtent || half.y < MinHalfExtent) continue;

            BoxColliderGeometry box;
            box.Center = (a + b) * 0.5f;
            box.HalfExtents = half;
            boxes.push_back(box);
        }

        return boxes;
    }
}
