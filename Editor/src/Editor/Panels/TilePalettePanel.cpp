#include "Editor/Panels/TilePalettePanel.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Scene/Components/TilemapComponent.h>

#include <imgui.h>

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

namespace ByteForge
{
    namespace
    {
        struct ToolButton
        {
            TileTool Tool;
            const char* Label;
            const char* Tooltip;
        };

        constexpr std::array ToolButtons{
            ToolButton{ TileTool::Paint,     "Paint", "Paint the chosen tiles (B), hold Shift to erase"                     },
            ToolButton{ TileTool::Erase,     "Erase", "Erase tiles (D)"                                                     },
            ToolButton{ TileTool::BoxFill,   "Box",   "Drag a rectangle to fill (U), hold Shift to erase it"                },
            ToolButton{ TileTool::FloodFill, "Fill",  "Fill connected cells of the same tile (G), hold Shift to erase them" },
            ToolButton{ TileTool::Pick,      "Pick",  "Pick a tile from the map (I), or Alt + click while painting"         }
        };

        void ApplyPick(TileBrush& brush, const TilesetData& data, const EditorUI::TileGridPick& pick)
        {
            const usize columns = pick.Columns;
            const usize firstColumn = std::min(pick.First % columns, pick.Last % columns);
            const usize lastColumn = std::max(pick.First % columns, pick.Last % columns);
            const usize firstRow = std::min(pick.First / columns, pick.Last / columns);
            const usize lastRow = std::max(pick.First / columns, pick.Last / columns);

            const usize width = lastColumn - firstColumn + 1;
            const usize height = lastRow - firstRow + 1;

            std::vector<u32> tiles(width * height, 0);
            for (usize row = firstRow; row <= lastRow; ++row)
            {
                for (usize column = firstColumn; column <= lastColumn; ++column)
                {
                    const usize index = row * columns + column;
                    const usize brushRow = lastRow - row;
                    tiles[brushRow * width + (column - firstColumn)] = index < data.Tiles.size() ? data.Tiles[index].Id : 0;
                }
            }

            brush.Size = { static_cast<i32>(width), static_cast<i32>(height) };
            brush.Tiles = std::move(tiles);
        }
    }

    TilePalettePanel::TilePalettePanel(EditorContext& context)
        : EditorPanel(context, Name) {}

    void TilePalettePanel::ShowTileset(const UUID tileset)
    {
        m_Open = true;
        RequestFocus();

        TileBrush& brush = GetContext().Brush;
        if (brush.Tileset == tileset) return;

        brush.Tileset = tileset;
        brush.ClearTiles();
    }

    void TilePalettePanel::OnImGuiRender()
    {
        if (!m_Open) return;

        if (ConsumeFocusRequest())
            ImGui::SetNextWindowFocus();

        ImGui::SetNextWindowSize(ImVec2(320.0f, 420.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(Name, &m_Open))
        {
            DrawTools();
            ImGui::Separator();
            DrawTiles();
        }
        ImGui::End();
    }

    void TilePalettePanel::DrawTools()
    {
        TileBrush& brush = GetContext().Brush;

        for (const ToolButton& button : ToolButtons)
        {
            const bool active = brush.Tool == button.Tool;
            if (active)
                ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));

            if (ImGui::Button(button.Label))
                brush.Tool = active ? TileTool::None : button.Tool;

            if (active)
                ImGui::PopStyleColor();

            ImGui::SetItemTooltip("%s", button.Tooltip);
            ImGui::SameLine();
        }
        ImGui::NewLine();

        const Entity selected = GetContext().SelectionContext.GetEntity();
        if (!selected.IsValid() || !selected.HasComponent<TilemapComponent>())
            ImGui::TextDisabled("Select an entity with a Tilemap to paint on it");
        else if (brush.IsActive())
            ImGui::TextDisabled("Painting on '%s', Escape stops", selected.GetTag().c_str());
    }

    void TilePalettePanel::DrawTiles()
    {
        EditorContext& context = GetContext();
        TileBrush& brush = context.Brush;

        UUID tileset = brush.Tileset;
        if (EditorUI::AssetReferenceField("Tileset", AssetType::Tileset, tileset, context.SelectionContext))
        {
            brush.Tileset = tileset;
            brush.ClearTiles();
        }

        if (!brush.Tileset.IsSet())
        {
            ImGui::TextDisabled("Choose a tileset, or double-click one in the Assets panel");
            return;
        }

        const TilesetData& data = AssetManager::Load<TilesetAsset>(brush.Tileset)->GetData();
        if (data.Tiles.empty())
        {
            ImGui::TextDisabled("This tileset has no tiles yet, add some in its inspector");
            return;
        }

        if (brush.Size != glm::ivec2(1))
            ImGui::TextDisabled("Brush: %d x %d tiles", brush.Size.x, brush.Size.y);

        ImGui::BeginChild("##tiles");

        if (const std::optional<EditorUI::TileGridPick> pick = EditorUI::TileGrid(data, brush.Tiles))
        {
            ApplyPick(brush, data, *pick);

            if (brush.Tool != TileTool::BoxFill && brush.Tool != TileTool::FloodFill)
                brush.Tool = TileTool::Paint;
        }

        ImGui::EndChild();
    }
}
