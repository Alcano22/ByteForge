#pragma once

#include <Engine/Core/Core.h>
#include <Engine/Scene/UUID.h>
#include <Engine/Scene/Components/TilemapComponent.h>

namespace ByteForge
{
    enum class TileTool : u8
    {
        None,
        Paint,
        Erase,
        Pick
    };

    struct TileBrush
    {
        TileTool Tool = TileTool::None;
        UUID Tileset{ 0 };
        u32 Tile = 0;

        [[nodiscard]] bool IsActive() const { return Tool != TileTool::None; }
        [[nodiscard]] TileRef GetTile() const { return { Tileset, Tile }; }
    };
}
