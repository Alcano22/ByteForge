#pragma once

#include <Engine/Core/Core.h>
#include <Engine/Scene/Components/TilemapComponent.h>
#include <Engine/Scene/TilemapEditing.h>
#include <Engine/Scene/UUID.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <vector>

namespace ByteForge
{
    enum class TileTool : u8
    {
        None,
        Paint,
        Erase,
        Pick,
        BoxFill,
        FloodFill
    };

    struct TileBrush
    {
        TileTool Tool = TileTool::None;
        UUID Tileset{ 0 };

        glm::ivec2 Size{ 1 };
        std::vector<u32> Tiles;

        [[nodiscard]] bool IsActive() const { return Tool != TileTool::None; }
        [[nodiscard]] bool HasTiles() const { return std::ranges::any_of(Tiles, [](const u32 id) { return id != 0; }); }
        [[nodiscard]] bool Contains(const u32 id) const { return std::ranges::find(Tiles, id) != Tiles.end(); }

        void SetSingle(const UUID tileset, const u32 tile)
        {
            Tileset = tileset;
            Size = glm::ivec2(1);
            Tiles = { tile };
        }

        void ClearTiles()
        {
            Size = glm::ivec2(1);
            Tiles.clear();
        }

        [[nodiscard]] TilePattern ToPattern(const bool erasing) const
        {
            if (erasing)
                return TilePattern::Eraser(Size);

            TilePattern pattern;
            pattern.Size = Size;
            pattern.Tiles.reserve(Tiles.size());
            for (const u32 id : Tiles)
                pattern.Tiles.push_back(TileRef{ id != 0 ? Tileset : UUID(0), id });
            return pattern;
        }
    };
}
