#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>

#include <span>
#include <vector>

namespace ByteForge
{
    struct ShadowAtlasRequest
    {
        f32 Importance = 0.0f;
        u32 Faces = 1;
        u32 MaxSize = 0;
    };

    struct ShadowAtlasTile
    {
        glm::uvec2 Offset{ 0 };
        u32 Size = 0;
    };

    [[nodiscard]] BYTEFORGE_API std::vector<std::vector<ShadowAtlasTile>> LayoutShadowAtlas(
        std::span<const ShadowAtlasRequest> requests, u32 atlasSize, u32 minTileSize, u32 maxTiles);
}
