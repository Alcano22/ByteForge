#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/Viewport/EditorCamera2D.h"
#include "Editor/Viewport/EditorCamera3D.h"
#include "Editor/Viewport/SceneGizmos.h"
#include "Editor/Viewport/SceneUI.h"
#include "Editor/Viewport/TransformGizmo.h"
#include "Editor/Viewport/ViewportCanvas.h"
#include "Editor/Tilemap/TileBrush.h"

#include <Engine/Scene/UUID.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/SceneRenderer.h>
#include <Engine/Renderer/OutlineRenderer.h>

#include <nlohmann/json.hpp>

#include <optional>
#include <span>
#include <vector>

namespace ByteForge
{
    class Entity;

    enum class SceneViewMode : u8
    {
        View2D,
        View3D
    };

    class ScenePanel : public EditorPanel
    {
    public:
        static constexpr const char* Name = "Scene";

        explicit ScenePanel(EditorContext& context);

        void OnUpdate(Timestep) override;
        void OnImGuiRender() override;

        void FocusSelection();

    private:
        struct TransformDrag
        {
            struct Mover
            {
                UUID EntityId;
                TransformComponent Before;
                TransformComponent StartWorld;
            };

            UUID PivotEntity;
            TransformComponent PivotStart;
            std::vector<Mover> Movers;
        };

        void HandleNavigation();
        void Navigate2D();
        void Navigate3D();
        void HandleToolShortcuts();
        void HandleSelection() const;
        void HandleAssetDrop();

        [[nodiscard]] bool Is3D() const { return m_ViewMode == SceneViewMode::View3D; }
        void SetViewMode(SceneViewMode mode);
        [[nodiscard]] std::optional<glm::vec2> ViewportToPlane(const glm::vec2& viewportPoint) const;
        [[nodiscard]] SceneGizmos::GizmoView MakeGizmoView() const;

        bool CollectOutline(Scene& scene, std::span<const Entity> roots, const Camera& camera);

        void DrawToolOverlay();
        void DrawSnapButton();
        void LoadSnap();
        void SaveSnap() const;
        void DrawShadingOverlay();
        void DrawParticleOverlay();

        bool DrawTransformGizmo();
        void CommitDrag();

        bool DrawRectGizmo(Entity selected);
        void CommitRectDrag(Entity entity);
        void CancelRectDrag();

        [[nodiscard]] bool IsTilemapSelected() const;
        bool HandleTilePainting();
        void FinishTileStroke();
        void DrawTileCursor(const TilemapComponent& tilemap, const TransformComponent& world,
                            glm::ivec2 cell, TileTool tool, bool erasing) const;

        void DrawStatusOverlay() const;

        void DrawListenerIcons() const;

        [[nodiscard]] TransformDrag BeginTransformDrag(Entity pivot, const TransformComponent& pivotWorld) const;
        void ApplyTransformDrag(const TransformDrag& drag, const TransformComponent& pivotWorld) const;

    private:
        struct RectDrag
        {
            UUID EntityId;
            RectTransformComponent Before;
        };

        struct TileStroke
        {
            UUID EntityId;
            nlohmann::json Before;
            glm::ivec2 Origin{ 0 };
            std::optional<glm::ivec2> LastCell;
            bool Erasing = false;
            bool Changed = false;
        };

        enum class Navigation3D : u8
        {
            None,
            Fly,
            Orbit,
            Pan
        };

        ViewportCanvas m_Canvas;
        SceneRenderer m_SceneRenderer;
        EditorCamera2D m_Camera;
        bool m_Panning = false;

        SceneViewMode m_ViewMode = SceneViewMode::View2D;
        EditorCamera3D m_Camera3D;
        Navigation3D m_Navigation = Navigation3D::None;

        OutlineRenderer m_Outline;
        bool m_HasOutline = false;

        TransformTool m_Tool = TransformTool::Move;
        TransformSpace m_Space = TransformSpace::Global;
        SnapSettings m_Snap;
        bool m_SnapLoaded = false;
        ColliderVisibility m_Colliders = ColliderVisibility::All;
        std::optional<TransformDrag> m_Drag;

        bool m_ShowUI = true;
        bool m_ShowCascades = false;
        bool m_ShowMotion = false;
        bool m_ShowBloom = true;
        bool m_ShowOcclusion = false;
        MeshShading m_Shading = MeshShading::Shaded;
        AntiAliasingMode m_AntiAliasing = AntiAliasingMode::FXAA;
        UIFrame m_UIFrame;
        std::optional<RectDrag> m_RectDrag;
        std::optional<TileStroke> m_TileStroke;
    };
}
