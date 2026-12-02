#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/ColliderGeometry.h"
#include "Engine/Scene/Components/TilemapComponent.h"

#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace ByteForge
{
    struct CellRect
    {
        glm::ivec2 Min{ 0 };
        glm::ivec2 Size{ 0 };

        bool operator==(const CellRect&) const = default;
    };

    [[nodiscard]] BYTEFORGE_API std::vector<CellRect> MergeCollidingCells(
        const TilemapComponent& tilemap, const std::function<bool(const TileRef&)>& collides);

    [[nodiscard]] BYTEFORGE_API bool IsCollidingTile(const TileRef& tile);

    [[nodiscard]] BYTEFORGE_API std::vector<BoxColliderGeometry> GetTilemapColliderBoxes(
        const TilemapComponent& tilemap, glm::vec2 scale);
}
