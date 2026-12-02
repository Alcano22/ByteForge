#include "Editor/Panels/ScenePanel.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"
#include "Editor/AssetPayload.h"
#include "Editor/Commands/EntityCommands.h"
#include "Editor/Viewport/SceneGizmos.h"
#include "Editor/Viewport/RectGizmo.h"
#include "Editor/Theme/EditorColors.h"

#include <Engine/Renderer/LineRenderer.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>
#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/ImGui/ImGuiWidgets.h>

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr f32 FocusPadding = 3.0f;
        constexpr f32 UIFocusPadding = 1.5f;
        constexpr f32 OverlayMargin = 8.0f;
        constexpr ImGuiKey SpaceToggleKey = ImGuiKey_X;
        constexpr const char* SpaceToggleKeyName = "X";

        const std::array<EditorUI::ToggleOption<TransformSpace>, 2> SpaceOptions{{
            { .Value = TransformSpace::Global, .Label = "Global" },
            { .Value = TransformSpace::Local,  .Label = "Local"  }
        }};

        const std::array<EditorUI::ToggleOption<bool>, 2> UIOptions{{
            { .Value = true,  .Label = "UI: On"  },
            { .Value = false, .Label = "UI: Off" }
        }};

        const std::array<EditorUI::ToggleOption<ColliderVisibility>, 3> ColliderOptions{{
            { .Value = ColliderVisibility::All,      .Label = "Colliders: All"      },
            { .Value = ColliderVisibility::Selected, .Label = "Colliders: Selected" },
            { .Value = ColliderVisibility::Off,      .Label = "Colliders: Off"      }
        }};

        struct ToolInfo
        {
            TransformTool Tool;
            const char* Name;
            EditorIcon Icon;
            ImGuiKey Key;
            const char* KeyName;
        };

        constexpr std::array Tools{
            ToolInfo{ TransformTool::Move,   "Move",   EditorIcon::ToolMove,   ImGuiKey_W, "W" },
            ToolInfo{ TransformTool::Rotate, "Rotate", EditorIcon::ToolRotate, ImGuiKey_E, "E" },
            ToolInfo{ TransformTool::Scale,  "Scale",  EditorIcon::ToolScale,  ImGuiKey_R, "R" }
        };

        const ToolInfo& GetToolInfo(const TransformTool tool)
        {
            return *std::ranges::find(Tools, tool, &ToolInfo::Tool);
        }

        bool AnyMouseClicked()
        {
            return ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
                   ImGui::IsMouseClicked(ImGuiMouseButton_Right) ||
                   ImGui::IsMouseClicked(ImGuiMouseButton_Middle);
        }

        struct TileToolInfo
        {
            TileTool Tool;
            const char* Name;
            ImGuiKey Key;
            const char* KeyName;
            const char* Tooltip;
        };

        constexpr std::array TileTools{
            TileToolInfo{ TileTool::Paint, "Paint", ImGuiKey_B, "B", "Paint the chosen tile, hold Shift to erase" },
            TileToolInfo{ TileTool::Erase, "Erase", ImGuiKey_D, "D", "Erase tiles"                                },
            TileToolInfo{ TileTool::Pick,  "Pick",  ImGuiKey_I, "I", "Pick a tile from the map, also Alt + click" }
        };

        f32 SafeDivide(const f32 value, const f32 divisor)
        {
            return std::abs(divisor) < 1e-6f ? 0.0f : value / divisor;
        }

        glm::vec2 LocalToWorld(const TransformComponent& world, const glm::vec2 local)
        {
            const glm::vec2 scaled = local * world.Scale;
            const f32 cosine = std::cos(world.Rotation);
            const f32 sine = std::sin(world.Rotation);
            return glm::vec2(world.Position) + glm::vec2(cosine * scaled.x - sine * scaled.y,
                                                         sine * scaled.x + cosine * scaled.y);
        }

        glm::vec2 WorldToLocal(const TransformComponent& world, const glm::vec2 point)
        {
            const glm::vec2 offset = point - glm::vec2(world.Position);
            const f32 cosine = std::cos(world.Rotation);
            const f32 sine = std::sin(world.Rotation);
            const glm::vec2 unrotated{ cosine * offset.x + sine * offset.y, -sine * offset.x + cosine * offset.y };
            return { SafeDivide(unrotated.x, world.Scale.x), SafeDivide(unrotated.y, world.Scale.y) };
        }

        template<typename F>
        void ForEachCellOnLine(glm::ivec2 from, const glm::ivec2 to, F&& visit)
        {
            const glm::ivec2 delta = glm::abs(to - from);
            const glm::ivec2 step{ from.x < to.x ? 1 : -1, from.y < to.y ? 1 : -1 };
            i32 error = delta.x - delta.y;

            while (true)
            {
                visit(from);
                if (from == to) return;

                const i32 doubled = error * 2;
                if (doubled > -delta.y)
                {
                    error -= delta.y;
                    from.x += step.x;
                }
                if (doubled < delta.x)
                {
                    error += delta.x;
                    from.y += step.y;
                }
            }
        }

        Ref<Sprite> ResolveBrushSprite(const TileBrush& brush)
        {
            if (!brush.GetTile().IsSet()) return nullptr;

            const TileData* tile = AssetManager::LoadTileset(brush.Tileset)->FindTile(brush.Tile);
            AssetMetadata metadata;
            if (tile == nullptr || !AssetRegistry::TryGetMetadata(tile->Sprite, metadata)) return nullptr;

            Ref<Sprite> sprite = AssetManager::LoadSprite(tile->Sprite);
            return sprite->GetTextureAsset()->GetState() == AssetLoadState::Loaded ? sprite : nullptr;
        }
    }

    ScenePanel::ScenePanel(EditorContext& context)
        : EditorPanel(context, Name),
          m_Canvas({
              .ClearColor = EditorColors::GetVec4(EditorColor::SceneBackground),
              .EntityIds = true,
              .UI = true
          }) {}

    void ScenePanel::OnUpdate(Timestep)
    {
        Scene* scene = GetContext().ActiveScene;
        if (scene == nullptr) return;

        m_Canvas.SetClearColor(EditorColors::GetVec4(EditorColor::SceneBackground));

        m_Camera.SetViewportSize(m_Canvas.GetSize());
        const Entity selected = GetContext().SelectionContext.GetEntity();

        m_UIFrame = SceneUI::ComputeFrame(*scene, GetContext().GameViewSize);

        m_Canvas.Render([&](Renderer2D& sprites, LineRenderer& lines)
        {
            const Camera& camera = m_Camera.GetCamera();

            lines.BeginScene(camera);
            SceneGizmos::DrawGrid(lines, m_Camera);
            lines.EndScene();

            scene->Render(sprites, camera);

            if (m_ShowUI)
                SceneUI::Render(*scene, m_Canvas.GetUIRenderer(), m_UIFrame, m_Camera);

            lines.BeginScene(camera);
            SceneGizmos::DrawColliders(lines, *scene, m_Camera, selected, m_Colliders);
            if (selected.IsValid() && !selected.HasComponent<RectTransformComponent>() &&
                !selected.HasComponent<CanvasComponent>())
                SceneGizmos::DrawSelection(lines, selected);
            lines.EndScene();
        });
    }

    void ScenePanel::OnImGuiRender()
    {
        if (!m_Open) return;

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        if (m_Canvas.IsHovered())
            flags |= ImGuiWindowFlags_NoMove;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        const bool visible = ImGui::Begin(GetName().c_str(), &m_Open, flags);
        ImGui::PopStyleVar();

        if (visible)
        {
            m_Canvas.Draw();
            HandleAssetDrop();

            if (m_ShowUI && GetContext().ActiveScene != nullptr)
                SceneUI::DrawOutlines(*GetContext().ActiveScene, m_UIFrame, m_Camera, m_Canvas);

            DrawToolOverlay();

            const bool painting = HandleTilePainting();
            const bool gizmoOwnsPointer = !painting && DrawTransformGizmo();

            HandleNavigation();
            HandleToolShortcuts();

            if (!painting && !gizmoOwnsPointer)
                HandleSelection();

            DrawStatusOverlay();
        }

        ImGui::End();
    }

    void ScenePanel::HandleNavigation()
    {
        const ImGuiIO& io = ImGui::GetIO();
        const bool hovered = m_Canvas.IsHovered();

        if (hovered && AnyMouseClicked())
            ImGui::SetWindowFocus();

        if (hovered &&
            (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Middle)))
            m_Panning = true;

        if (m_Panning)
        {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle))
                m_Camera.Pan({ io.MouseDelta.x, io.MouseDelta.y });
            else
                m_Panning = false;
        }

        if (hovered && io.MouseWheel != 0.0f)
            m_Camera.ZoomAt(m_Canvas.ToViewport(io.MousePos), io.MouseWheel);

        if (ImGui::Shortcut(ImGuiKey_F))
            FocusSelection();
    }

    void ScenePanel::HandleToolShortcuts()
    {
        if (m_Drag || m_RectDrag || m_TileStroke) return;

        TileBrush& brush = GetContext().Brush;

        for (const ToolInfo& tool : Tools)
        {
            if (ImGui::Shortcut(tool.Key))
            {
                m_Tool = tool.Tool;
                brush.Tool = TileTool::None;
            }
        }

        if (IsTilemapSelected())
        {
            for (const TileToolInfo& tool : TileTools)
            {
                if (ImGui::Shortcut(tool.Key))
                    brush.Tool = tool.Tool;
            }

            if (brush.IsActive() && ImGui::Shortcut(ImGuiKey_Escape))
                brush.Tool = TileTool::None;
        }

        if (ImGui::Shortcut(SpaceToggleKey))
            m_Space = EditorUI::NextOption(m_Space, SpaceOptions);
    }

    void ScenePanel::HandleSelection() const
    {
        if (!m_Canvas.IsHovered() || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return;
        if (ImGui::IsAnyItemHovered()) return;

        Scene* scene = GetContext().ActiveScene;
        if (scene == nullptr) return;

        Selection& selection = GetContext().SelectionContext;

        if (m_ShowUI)
        {
            const glm::vec2 world = SceneUI::ToWorld(ImGui::GetIO().MousePos, m_Camera, m_Canvas);
            if (const Entity element = SceneUI::Pick(*scene, m_UIFrame, world); element.IsValid())
            {
                selection.Select(element);
                return;
            }
        }

        const u32 pickingId = m_Canvas.ReadEntityId(m_Canvas.ToViewport(ImGui::GetIO().MousePos));
        if (const Entity picked = scene->FindEntityByPickingId(pickingId); picked.IsValid())
            selection.Select(picked);
        else
            selection.ClearEntity();
    }

    void ScenePanel::HandleAssetDrop()
    {
        const glm::vec2 size = m_Canvas.GetSize();
        if (size.x < 1.0f || size.y < 1.0f || !ImGui::BeginDragDropTarget()) return;

        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(AssetPayloadType))
        {
            if (const auto asset = ReadAssetPayload(payload); asset && asset->Type == AssetType::Prefab)
            {
                const glm::vec2 world = m_Camera.ViewportToWorld(m_Canvas.ToViewport(ImGui::GetIO().MousePos));
                GetContext().InstantiatePrefab(UUID(asset->Handle), {}, world);
            }
        }

        ImGui::EndDragDropTarget();
    }

    void ScenePanel::FocusSelection()
    {
        const Entity selected = GetContext().SelectionContext.GetEntity();
        if (!selected.IsValid()) return;

        if (selected.HasComponent<RectTransformComponent>() && GetContext().ActiveScene != nullptr)
        {
            const auto layout = SceneUI::FindElement(*GetContext().ActiveScene, m_UIFrame, selected);
            if (!layout) return;

            const GameUI::Rect& bounds = layout->Element.Bounds;
            const glm::vec2 worldSize = bounds.GetSize() * glm::vec2(glm::length(m_UIFrame.AxisX),
                                                                     glm::length(m_UIFrame.AxisY));
            const glm::vec2 viewSize = glm::max(m_Canvas.GetSize(), glm::vec2(1.0f));
            const f32 height = std::max({ worldSize.x * viewSize.y / viewSize.x, worldSize.y, 0.1f });
            m_Camera.Focus(m_UIFrame.ToWorld(bounds.GetCenter()), height * UIFocusPadding);
            return;
        }

        const TransformComponent transform = selected.GetWorldTransform();
        const glm::vec2 extent = glm::abs(transform.Scale);
        m_Camera.Focus(glm::vec2(transform.Position), std::max({ extent.x, extent.y, 1.0f }) * FocusPadding);
    }

    void ScenePanel::DrawToolOverlay()
    {
        const ImVec2 min = m_Canvas.GetScreenMin();
        ImGui::SetCursorScreenPos(ImVec2(min.x + OverlayMargin, min.y + OverlayMargin));

        EditorContext& context = GetContext();
        const EditorIcons& icons = context.Icons;
        TileBrush& brush = context.Brush;
        const bool tilemapSelected = IsTilemapSelected();

        for (const ToolInfo& tool : Tools)
        {
            ImGui::PushID(tool.Name);
            const bool active = m_Tool == tool.Tool && !(tilemapSelected && brush.IsActive());
            if (EditorUI::IconButton("##tool", icons.Get(tool.Icon), active) && !m_Drag)
            {
                m_Tool = tool.Tool;
                brush.Tool = TileTool::None;
            }
            ImGui::PopID();

            ImGui::SetItemTooltip("%s (%s)", tool.Name, tool.KeyName);
            ImGui::SameLine();
        }

        if (tilemapSelected)
        {
            ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 3.0f);

            for (const TileToolInfo& tool : TileTools)
            {
                const bool active = brush.Tool == tool.Tool;
                if (active)
                    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));

                if (ImGui::Button(tool.Name))
                    brush.Tool = active ? TileTool::None : tool.Tool;

                if (active)
                    ImGui::PopStyleColor();

                ImGui::SetItemTooltip("%s (%s)", tool.Tooltip, tool.KeyName);
                ImGui::SameLine();
            }
        }

        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x *  3.0f);

        ImGui::BeginDisabled(m_Tool != TransformTool::Move);
        EditorUI::ToggleButton("space", m_Space, SpaceOptions, SpaceToggleKeyName);
        ImGui::EndDisabled();

        ImGui::SameLine();
        EditorUI::ToggleButton("colliders", m_Colliders, ColliderOptions);

        ImGui::SameLine();
        EditorUI::ToggleButton("ui", m_ShowUI, UIOptions);

        ImGui::NewLine();
    }

    bool ScenePanel::DrawTransformGizmo()
    {
        EditorContext& context = GetContext();
        const Entity selected = context.SelectionContext.GetEntity();

        if (!context.IsEditing() || !selected.IsValid())
        {
            m_Drag.reset();
            CancelRectDrag();
            return false;
        }

        if (selected.HasComponent<RectTransformComponent>())
        {
            m_Drag.reset();
            return DrawRectGizmo(selected);
        }
        CancelRectDrag();

        if (selected.HasComponent<CanvasComponent>())
        {
            m_Drag.reset();
            return false;
        }

        const TransformComponent before = selected.GetComponent<TransformComponent>();
        TransformComponent world = selected.GetWorldTransform();

        const GizmoInteraction interaction = TransformGizmo::Manipulate(world, m_Tool, m_Space, m_Camera,
                                                                        m_Canvas, ImGui::GetIO().KeyCtrl);

        if (interaction.Changed)
            selected.SetWorldTransform(world);
        if (interaction.Active && !m_Drag)
            m_Drag = TransformDrag{ .EntityId = selected.GetUUID(), .Before = before };
        else if (!interaction.Active && m_Drag)
            CommitDrag(selected);

        return interaction.Hovered || interaction.Active;
    }

    void ScenePanel::CommitDrag(const Entity entity)
    {
        const TransformDrag drag = *m_Drag;
        m_Drag.reset();

        EditorContext& context = GetContext();
        if (context.ActiveScene == nullptr || drag.EntityId != entity.GetUUID()) return;

        const TransformComponent& after = entity.GetComponent<TransformComponent>();
        if (after == drag.Before) return;

        const std::string name = std::format("{} '{}'", GetToolInfo(m_Tool).Name, entity.GetTag());
        context.History.Record(MakeScope<ModifyTransformCommand>(*context.ActiveScene, drag.EntityId,
                                                                 name, drag.Before, after));
    }

    bool ScenePanel::DrawRectGizmo(const Entity selected)
    {
        Scene& scene = *GetContext().ActiveScene;

        const std::optional<SceneUI::ElementLayout> layout = m_ShowUI
                                                           ? SceneUI::FindElement(scene, m_UIFrame, selected)
                                                           : std::nullopt;
        if (!layout)
        {
            CancelRectDrag();
            return false;
        }

        const glm::vec2 world = SceneUI::ToWorld(ImGui::GetIO().MousePos, m_Camera, m_Canvas);
        const Entity onTop = SceneUI::Pick(scene, m_UIFrame, world);
        const bool canGrabBody = !onTop.IsValid() || onTop == selected;

        auto& transform = selected.GetComponent<RectTransformComponent>();
        const RectTransformComponent before = transform;

        const GizmoInteraction interaction = RectGizmo::Manipulate(selected.GetUUID(), transform, layout->Element,
                                                                   layout->Scale, m_UIFrame, m_Camera, m_Canvas,
                                                                   canGrabBody, ImGui::GetIO().KeyCtrl);

        if (interaction.Active && !m_RectDrag)
            m_RectDrag = RectDrag{ .EntityId = selected.GetUUID(), .Before = before };
        else if (!interaction.Active && m_RectDrag)
            CommitRectDrag(selected);

        return interaction.Hovered || interaction.Active;
    }

    void ScenePanel::CommitRectDrag(const Entity entity)
    {
        const RectDrag drag = *m_RectDrag;
        m_RectDrag.reset();

        EditorContext& context = GetContext();
        if (context.ActiveScene == nullptr || drag.EntityId != entity.GetUUID()) return;

        auto& transform = entity.GetComponent<RectTransformComponent>();
        if (transform == drag.Before) return;

        const RectTransformComponent after = transform;
        transform = drag.Before;
        nlohmann::json beforeJson = SceneSerializer::SerializeEntity(entity);
        transform = after;
        nlohmann::json afterJson = SceneSerializer::SerializeEntity(entity);

        const std::string name = std::format("Edit Rect '{}'", entity.GetTag());
        context.History.Record(MakeScope<ModifyEntityCommand>(*context.ActiveScene, name,
                                                              std::move(beforeJson), std::move(afterJson)));
    }

    void ScenePanel::CancelRectDrag()
    {
        RectGizmo::Cancel();
        m_RectDrag.reset();
    }

    bool ScenePanel::IsTilemapSelected() const
    {
        const EditorContext& context = GetContext();
        const Entity selected = context.SelectionContext.GetEntity();
        return context.IsEditing() && selected.IsValid() && selected.HasComponent<TilemapComponent>();
    }

    bool ScenePanel::HandleTilePainting()
    {
        EditorContext& context = GetContext();
        TileBrush& brush = context.Brush;

        if (!IsTilemapSelected() || !brush.IsActive())
        {
            if (m_TileStroke)
                FinishTileStroke();
            return false;
        }

        const Entity selected = context.SelectionContext.GetEntity();
        auto& tilemap = selected.GetComponent<TilemapComponent>();
        const TransformComponent world = selected.GetWorldTransform();

        const glm::vec2 mouseWorld = m_Camera.ViewportToWorld(m_Canvas.ToViewport(ImGui::GetIO().MousePos));
        const glm::ivec2 cell = tilemap.LocalToCell(WorldToLocal(world, mouseWorld));

        const ImGuiIO& io = ImGui::GetIO();
        TileTool tool = brush.Tool;
        if (io.KeyShift)
            tool = TileTool::Erase;
        else if (io.KeyAlt)
            tool = TileTool::Pick;

        const bool overCanvas = m_Canvas.IsHovered() && !ImGui::IsAnyItemHovered();
        if (overCanvas)
            DrawTileCursor(tilemap, world, cell, tool);

        if (tool == TileTool::Pick)
        {
            if (overCanvas && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                if (const TileRef picked = tilemap.GetTile(cell); picked.IsSet())
                {
                    brush.Tileset = picked.Tileset;
                    brush.Tile = picked.Tile;
                    brush.Tool = TileTool::Paint;
                }
            }
            return true;
        }

        if (overCanvas && !m_TileStroke && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            m_TileStroke = TileStroke{ .EntityId = selected.GetUUID(), .Before = SceneSerializer::SerializeEntity(selected) };

        if (m_TileStroke && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            const TileRef tile = tool == TileTool::Erase ? TileRef{} : brush.GetTile();

            if (tool == TileTool::Erase || tile.IsSet())
            {
                ForEachCellOnLine(m_TileStroke->LastCell.value_or(cell), cell, [&](const glm::ivec2 target)
                {
                    if (tilemap.GetTile(target) == tile) return;
                    tilemap.SetTile(target, tile);
                    m_TileStroke->Changed = true;
                });
            }
            m_TileStroke->LastCell = cell;
        }

        if (m_TileStroke && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
            FinishTileStroke();

        return true;
    }

    void ScenePanel::FinishTileStroke()
    {
        const TileStroke stroke = std::move(*m_TileStroke);
        m_TileStroke.reset();

        EditorContext& context = GetContext();
        if (!stroke.Changed || context.ActiveScene == nullptr) return;

        const Entity entity = context.ActiveScene->FindEntityByUUID(stroke.EntityId);
        if (!entity.IsValid()) return;

        context.History.Record(MakeScope<ModifyEntityCommand>(*context.ActiveScene,
                                                              std::format("Paint Tiles on '{}'", entity.GetTag()),
                                                              stroke.Before, SceneSerializer::SerializeEntity(entity)));
    }

    void ScenePanel::DrawTileCursor(const TilemapComponent& tilemap, const TransformComponent& world,
                                    const glm::ivec2 cell, const TileTool tool) const
    {
        const glm::vec2 min = glm::vec2(cell) * tilemap.CellSize;
        const glm::vec2 max = min + tilemap.CellSize;

        const auto toScreen = [&](const glm::vec2 local)
        {
            return SceneUI::ToScreen(LocalToWorld(world, local), m_Camera, m_Canvas);
        };

        const std::array<ImVec2, 4> corners{ toScreen(min), toScreen({ max.x, min.y }), toScreen(max),
                                             toScreen({ min.x, max.y }) };

        ImDrawList& drawList = *ImGui::GetWindowDrawList();

        if (tool == TileTool::Paint)
        {
            if (const Ref<Sprite> sprite = ResolveBrushSprite(GetContext().Brush))
            {
                const glm::vec2 uvMin = sprite->GetUVMin();
                const glm::vec2 uvMax = sprite->GetUVMax();
                UI::DrawImageQuad(drawList, sprite->GetTexture(), corners,
                                  { ImVec2(uvMin.x, uvMax.y), ImVec2(uvMax.x, uvMax.y),
                                    ImVec2(uvMax.x, uvMin.y), ImVec2(uvMin.x, uvMin.y) },
                                  IM_COL32(255, 255, 255, 150));
            }
        }

        const ImU32 color = tool == TileTool::Erase ? IM_COL32(255, 90, 90, 255)
                          : tool == TileTool::Pick  ? IM_COL32(110, 190, 255, 255)
                                                    : IM_COL32(255, 255, 255, 220);
        drawList.AddPolyline(corners.data(), static_cast<i32>(corners.size()), color, ImDrawFlags_Closed, 1.5f);
    }

    void ScenePanel::DrawStatusOverlay() const
    {
        std::string text = std::format("Zoom {:.0f}%", m_Camera.GetZoom() * 100.0f);

        if (m_Canvas.IsHovered())
        {
            const glm::vec2 world = m_Camera.ViewportToWorld(m_Canvas.ToViewport(ImGui::GetIO().MousePos));
            text = std::format("X {:.2f}   Y {:.2f}   {}", world.x, world.y, text);

            if (IsTilemapSelected())
            {
                const Entity selected = GetContext().SelectionContext.GetEntity();
                const glm::ivec2 cell = selected.GetComponent<TilemapComponent>()
                                                .LocalToCell(WorldToLocal(selected.GetWorldTransform(), world));
                text = std::format("Cell {}, {}   {}", cell.x, cell.y, text);
            }
        }

        const ImVec2 min = m_Canvas.GetScreenMin();
        const ImVec2 position{ min.x + 8.0f, min.y + m_Canvas.GetSize().y - ImGui::GetTextLineHeight() - 6.0f };
        ImGui::GetWindowDrawList()->AddText(position, ImGui::GetColorU32(ImGuiCol_TextDisabled), text.c_str());
    }
}
