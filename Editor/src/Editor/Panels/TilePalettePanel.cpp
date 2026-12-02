#include "Editor/Panels/TilePalettePanel.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Scene/Components/TilemapComponent.h>

#include <imgui.h>

#include <array>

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
            ToolButton{ TileTool::Paint, "Paint", "Paint the chosen tile (B), hold Shift to erase"              },
            ToolButton{ TileTool::Erase, "Erase", "Erase tiles (D)"                                             },
            ToolButton{ TileTool::Pick,  "Pick",  "Pick a tile from the map (I), or Alt + click while painting" }
        };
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
        brush.Tile = 0;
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
            brush.Tile = 0;
        }

        if (!brush.Tileset.IsSet())
        {
            ImGui::TextDisabled("Choose a tileset, or double-click one in the Assets panel");
            return;
        }

        const TilesetData& data = AssetManager::LoadTileset(brush.Tileset)->GetData();
        if (data.Tiles.empty())
        {
            ImGui::TextDisabled("This tileset has no tiles yet, add some in its inspector");
            return;
        }

        ImGui::BeginChild("##tiles");

        const std::optional<u32> selected = brush.Tile != 0 ? std::optional<u32>(brush.Tile) : std::nullopt;
        if (const std::optional<u32> clicked = EditorUI::TileGrid(data, selected))
        {
            brush.Tile = *clicked;
            brush.Tool = TileTool::Paint;
        }

        ImGui::EndChild();
    }
}
