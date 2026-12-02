#pragma once

#include "Editor/EditorPanel.h"

#include <Engine/Scene/UUID.h>

namespace ByteForge
{
    class TilePalettePanel : public EditorPanel
    {
    public:
        static constexpr const char* Name = "Tile Palette";

        explicit TilePalettePanel(EditorContext& context);

        void ShowTileset(UUID tileset);

        void OnImGuiRender() override;

    private:
        void DrawTools();
        void DrawTiles();
    };
}
