#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/Components/TilemapComponent.h"

#include <glm/glm.hpp>

#include <optional>
#include <vector>

namespace ByteForge
{
    struct TilePattern
    {
        glm::ivec2 Size{ 1 };
        std::vector<TileRef> Tiles;
        bool Erases = false;

        [[nodiscard]] static TilePattern Single(const TileRef& tile) { return { glm::ivec2(1), { tile }, false }; }
        [[nodiscard]] static TilePattern Eraser(const glm::ivec2 size = glm::ivec2(1)) { return { size, {}, true }; }

        [[nodiscard]] BYTEFORGE_API std::optional<TileRef> At(glm::ivec2 offset) const;
    };

    namespace TilemapEditing
    {
        inline constexpr usize MaxFloodFillCells = 65536;

        BYTEFORGE_API bool Stamp(TilemapComponent& tilemap, const TilePattern& pattern,
                                 glm::ivec2 at, glm::ivec2 anchor);

        BYTEFORGE_API bool FillRect(TilemapComponent& tilemap, const TilePattern& pattern, glm::ivec2 a, glm::ivec2 b);

        [[nodiscard]] BYTEFORGE_API Result<bool> FloodFill(TilemapComponent& tilemap, const TilePattern& pattern,
                                                           glm::ivec2 start, usize maxCells = MaxFloodFillCells);
    }
}
