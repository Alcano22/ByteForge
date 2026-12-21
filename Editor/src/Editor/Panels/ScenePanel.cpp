#include "Editor/Panels/ScenePanel.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"
#include "Editor/EditorState.h"
#include "Editor/AssetPayload.h"
#include "Editor/Commands/CompositeCommand.h"
#include "Editor/Commands/EntityCommands.h"
#include "Editor/Viewport/SceneGizmos.h"
#include "Editor/Viewport/RectGizmo.h"
#include "Editor/Theme/EditorColors.h"

#include <Engine/Core/Log.h>
#include <Engine/Math/MathUtils.h>
#include <Engine/Renderer/LineRenderer.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>
#include <Engine/Scene/SceneCamera.h>
#include <Engine/Scene/TilemapEditing.h>
#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/ImGui/ImGuiWidgets.h>

#include <nlohmann/json.hpp>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr f32 FocusPadding      = 3.0f;
        constexpr f32 UIFocusPadding    = 1.5f;
        constexpr f32 MultiFocusPadding = 1.3f;
        constexpr f32 OverlayMargin     = 8.0f;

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

        const std::array<EditorUI::ToggleOption<bool>, 2> CascadeOptions{{
            { .Value = false, .Label = "Cascades: Off" },
            { .Value = true,  .Label = "Cascades: On"  }
        }};

        const std::array<EditorUI::ToggleOption<AntiAliasingMode>, 3> AntiAliasingOptions{{
            { .Value = AntiAliasingMode::TAA,  .Label = "AA: TAA"  },
            { .Value = AntiAliasingMode::FXAA, .Label = "AA: FXAA" },
            { .Value = AntiAliasingMode::None, .Label = "AA: Off"  }
        }};

        const std::array<EditorUI::ToggleOption<bool>, 2> MotionOptions{{
            { .Value = false, .Label = "Motion: Off" },
            { .Value = true,  .Label = "Motion: On"  }
        }};

        const std::array<EditorUI::ToggleOption<bool>, 2> BloomOptions{{
            { .Value = true,  .Label = "Bloom: On"  },
            { .Value = false, .Label = "Bloom: Off" }
        }};

        const std::array<EditorUI::ToggleOption<bool>, 2> OcclusionOptions{{
            { .Value = false, .Label = "AO View: Off" },
            { .Value = true,  .Label = "AO View: On"  }
        }};

        const std::array<EditorUI::ToggleOption<ColliderVisibility>, 3> ColliderOptions{{
            { .Value = ColliderVisibility::All,      .Label = "Colliders: All"      },
            { .Value = ColliderVisibility::Selected, .Label = "Colliders: Selected" },
            { .Value = ColliderVisibility::Off,      .Label = "Colliders: Off"      }
        }};

        const std::array<EditorUI::ToggleOption<SceneViewMode>, 2> ViewModeOptions{{
            { .Value = SceneViewMode::View2D, .Label = "2D" },
            { .Value = SceneViewMode::View3D, .Label = "3D" }
        }};

        struct ShadingInfo
        {
            MeshShading Shading;
            const char* Name;
            const char* Tooltip;
        };

        constexpr std::array Shadings{
            ShadingInfo{ MeshShading::Wireframe, "Wire",   "Wireframe: every edge, see-through"                },
            ShadingInfo{ MeshShading::Flat,      "Flat",   "Flat Color: base color and textures, no lighting"  },
            ShadingInfo{ MeshShading::Shaded,    "Shaded", "Shaded: scene lights on a plain background"        },
            ShadingInfo{ MeshShading::Full,      "Render", "Render: environment, HDRI, bloom, AO and TAA"      }
        };

        constexpr f32 UnboundedView = 1e30f;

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
            TileToolInfo{ TileTool::Paint,     "Paint", ImGuiKey_B, "B", "Paint the chosen tiles, hold Shift to erase"                },
            TileToolInfo{ TileTool::Erase,     "Erase", ImGuiKey_D, "D", "Erase tiles"                                                },
            TileToolInfo{ TileTool::BoxFill,   "Box",   ImGuiKey_U, "U", "Drag a rectangle to fill, hold Shift to erase it"           },
            TileToolInfo{ TileTool::FloodFill, "Fill",  ImGuiKey_G, "G", "Fill connected cells of the same tile, hold Shift to erase" },
            TileToolInfo{ TileTool::Pick,      "Pick",  ImGuiKey_I, "I", "Pick a tile from the map, also Alt + click"                 }
        };

        constexpr i32 MaxGhostCells = 1024;

        glm::vec2 LocalToWorld(const TransformComponent& world, const glm::vec2 local)
        {
            const glm::vec2 scaled = local * world.GetScale2D();
            const f32 angle = world.GetRotation2D();
            const f32 cosine = std::cos(angle);
            const f32 sine = std::sin(angle);
            return glm::vec2(world.Position) + glm::vec2(cosine * scaled.x - sine * scaled.y,
                                                         sine * scaled.x + cosine * scaled.y);
        }

        glm::vec2 WorldToLocal(const TransformComponent& world, const glm::vec2 point)
        {
            const glm::vec2 scale = world.GetScale2D();
            const glm::vec2 offset = point - glm::vec2(world.Position);
            const f32 angle = world.GetRotation2D();
            const f32 cosine = std::cos(angle);
            const f32 sine = std::sin(angle);
            const glm::vec2 unrotated{ cosine * offset.x + sine * offset.y, -sine * offset.x + cosine * offset.y };
            return { SafeDivide(unrotated.x, scale.x, 0.0f), SafeDivide(unrotated.y, scale.y, 0.0f) };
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

        Ref<Sprite> ResolveTileSprite(const TileRef& tile)
        {
            if (!tile.IsSet())
                return nullptr;

            const TileData* data = AssetManager::Load<TilesetAsset>(tile.Tileset)->FindTile(tile.Tile);
            AssetMetadata metadata;
            if (data == nullptr || !AssetRegistry::TryGetMetadata(data->Sprite, metadata))
                return nullptr;

            Ref<Sprite> sprite = AssetManager::LoadSprite(data->Sprite);
            return sprite->GetTextureAsset()->GetState() == AssetLoadState::Loaded ? sprite : nullptr;
        }

        constexpr f32 FocusPadding3D = 1.2f;

        TransformComponent FollowPivot(const TransformComponent& pivotStart, const TransformComponent& pivotNow,
                                       const TransformComponent& start)
        {
            const auto ratio = [](const f32 now, const f32 before)
            {
                return std::abs(before) > 1e-6f ? now / before : 1.0f;
            };
            const glm::vec3 scaleRatio{ ratio(pivotNow.Scale.x, pivotStart.Scale.x),
                                        ratio(pivotNow.Scale.y, pivotStart.Scale.y),
                                        ratio(pivotNow.Scale.z, pivotStart.Scale.z) };

            const glm::vec3 offset = glm::conjugate(pivotStart.Rotation) * (start.Position - pivotStart.Position);

            TransformComponent result;
            result.Position = pivotNow.Position + pivotNow.Rotation * (offset * scaleRatio);
            result.Rotation = glm::normalize(pivotNow.Rotation * glm::conjugate(pivotStart.Rotation) * start.Rotation);
            result.Scale = start.Scale * scaleRatio;
            return result;
        }

        template<typename Fn>
        void ForEachInTree(const Entity root, Fn&& visit)
        {
            visit(root);
            for (const Entity child : root.GetChildren())
                ForEachInTree(child, visit);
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
        m_Camera3D.SetViewportSize(m_Canvas.GetSize());

        const Selection& selection = GetContext().SelectionContext;
        const std::vector<Entity> selected(selection.GetEntities().begin(), selection.GetEntities().end());
        const std::vector<Entity> selectedRoots = selection.GetTopLevelEntities();

        const bool view3D = Is3D();
        const Camera& camera = view3D ? m_Camera3D.GetCamera() : m_Camera.GetCamera();

        m_UIFrame = SceneUI::ComputeFrame(*scene, GetContext().GameViewSize);

        const bool outlined = CollectOutline(*scene, selectedRoots, camera);

        const Entity gameCamera = scene->GetPrimaryCamera();
        TonemapSettings tonemap = gameCamera.IsValid() ? gameCamera.GetComponent<CameraComponent>().Tonemap
                                                       : TonemapSettings{};

        const MeshShading shading = view3D ? m_Shading : MeshShading::Full;
        const bool render = shading == MeshShading::Full;

        tonemap.AntiAliasing = !render && m_AntiAliasing == AntiAliasingMode::TAA ? AntiAliasingMode::FXAA
                                                                                  : m_AntiAliasing;
        tonemap.Bloom.Enabled = tonemap.Bloom.Enabled && m_ShowBloom && render;

        const RenderPipelineData pipeline = GetContext().GetRenderPipeline();
        tonemap = pipeline.Limit(tonemap);

        MeshRenderer& meshRenderer = m_Canvas.GetMeshRenderer();
        meshRenderer.SetShading(shading);
        meshRenderer.SetShadowCascadeDebug(view3D && m_ShowCascades);
        meshRenderer.SetAmbientOcclusionDebug(view3D && m_ShowOcclusion && render);
        meshRenderer.SetPipeline(pipeline);
        m_Canvas.SetMotionVectorDebug(view3D && m_ShowMotion);

        m_Canvas.Render(tonemap,
            [&](MeshRenderer& meshes)
            {
                m_SceneRenderer.PrepareRendering(*scene, meshes, camera);
            },
            [&](MeshRenderer& meshes)
            {
                m_SceneRenderer.RenderMeshes(*scene, meshes, camera, view3D && render);
            },
            [&](Renderer2D& sprites, LineRenderer& lines)
            {
                lines.BeginScene(camera);
                if (view3D)
                    SceneGizmos::DrawGrid(lines, m_Camera3D);
                else
                    SceneGizmos::DrawGrid(lines, m_Camera);
                lines.EndScene();

                m_SceneRenderer.RenderSprites(*scene, sprites, camera);

                if (m_ShowUI && !view3D)
                    SceneUI::Render(*scene, m_Canvas.GetUIRenderer(), m_UIFrame, m_Camera);

                lines.BeginScene(camera);
                SceneGizmos::DrawColliders2D(lines, *scene, MakeGizmoView(), selected, m_Colliders);
                if (view3D)
                    SceneGizmos::DrawColliders3D(lines, *scene, selected, m_Colliders);

                if (!outlined)
                {
                    for (const Entity root : selectedRoots)
                    {
                        if (!root.HasComponent<RectTransformComponent>() && !root.HasComponent<CanvasComponent>())
                            SceneGizmos::DrawSelection(lines, root);
                    }
                }

                for (const Entity entity : selected)
                {
                    SceneGizmos::DrawLight3D(lines, entity);
                    SceneGizmos::DrawAudioSource(lines, entity, view3D);
                    SceneGizmos::DrawParticleEmitter(lines, entity, view3D);
                }
                lines.EndScene();
            });

        m_HasOutline = m_Outline.End(EditorColors::GetVec4(EditorColor::Selection));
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
            if (m_HasOutline)
                m_Canvas.DrawOverlay(m_Outline.GetOverlay());

            HandleAssetDrop();

            if (m_ShowUI && !Is3D() && GetContext().ActiveScene != nullptr)
                SceneUI::DrawOutlines(*GetContext().ActiveScene, m_UIFrame, m_Camera, m_Canvas);

            DrawListenerIcons();
            DrawToolOverlay();

            if (Is3D())
                DrawShadingOverlay();

            DrawParticleOverlay();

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
        if (m_Canvas.IsHovered() && AnyMouseClicked())
            ImGui::SetWindowFocus();

        if (Is3D())
            Navigate3D();
        else
            Navigate2D();

        if (m_Navigation != Navigation3D::Fly && ImGui::Shortcut(ImGuiKey_F))
            FocusSelection();
    }

    void ScenePanel::Navigate2D()
    {
        const ImGuiIO& io = ImGui::GetIO();
        const bool hovered = m_Canvas.IsHovered();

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
    }

    void ScenePanel::Navigate3D()
    {
        const ImGuiIO& io = ImGui::GetIO();
        const bool hovered = m_Canvas.IsHovered();

        if (hovered && m_Navigation == Navigation3D::None)
        {
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                m_Navigation = Navigation3D::Fly;
            else if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
                m_Navigation = Navigation3D::Pan;
            else if (io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                m_Navigation = Navigation3D::Orbit;
        }

        const glm::vec2 delta{ io.MouseDelta.x, io.MouseDelta.y };

        switch (m_Navigation)
        {
            case Navigation3D::Fly:
            {
                if (!ImGui::IsMouseDown(ImGuiMouseButton_Right))
                {
                    m_Navigation = Navigation3D::None;
                    break;
                }

                const auto axis = [](const ImGuiKey positive, const ImGuiKey negative)
                {
                    return (ImGui::IsKeyDown(positive) ? 1.0f : 0.0f) - (ImGui::IsKeyDown(negative) ? 1.0f : 0.0f);
                };

                m_Camera3D.Fly(delta, { axis(ImGuiKey_D, ImGuiKey_A), axis(ImGuiKey_E, ImGuiKey_Q),
                                        axis(ImGuiKey_W, ImGuiKey_S) }, io.DeltaTime, io.KeyShift);

                if (io.MouseWheel != 0.0f)
                    m_Camera3D.ChangeSpeed(io.MouseWheel);
                break;
            }

            case Navigation3D::Orbit:
                if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
                    m_Camera3D.Orbit(delta);
                else
                    m_Navigation = Navigation3D::None;
                break;

            case Navigation3D::Pan:
                if (ImGui::IsMouseDown(ImGuiMouseButton_Middle))
                    m_Camera3D.Pan(delta);
                else
                    m_Navigation = Navigation3D::None;
                break;

            case Navigation3D::None:
                if (hovered && io.MouseWheel != 0.0f)
                    m_Camera3D.Dolly(io.MouseWheel);
                break;
        }
    }

    void ScenePanel::HandleToolShortcuts()
    {
        if (m_Drag || m_RectDrag || m_TileStroke || m_Navigation == Navigation3D::Fly) return;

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
        if (Is3D() && ImGui::GetIO().KeyAlt) return;

        Scene* scene = GetContext().ActiveScene;
        if (scene == nullptr) return;

        Selection& selection = GetContext().SelectionContext;
        const bool additive = ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift;

        const auto pick = [&selection, additive](const Entity entity)
        {
            if (additive)
                selection.ToggleEntity(entity);
            else
                selection.Select(entity);
        };

        if (m_ShowUI && !Is3D())
        {
            const glm::vec2 world = SceneUI::ToWorld(ImGui::GetIO().MousePos, m_Camera, m_Canvas);
            if (const Entity element = SceneUI::Pick(*scene, m_UIFrame, world); element.IsValid())
            {
                pick(element);
                return;
            }
        }

        const u32 pickingId = m_Canvas.ReadEntityId(m_Canvas.ToViewport(ImGui::GetIO().MousePos));
        if (const Entity picked = scene->FindEntityByPickingId(pickingId); picked.IsValid())
            pick(picked);
        else if (!additive)
            selection.ClearEntity();
    }

    void ScenePanel::HandleAssetDrop()
    {
        const glm::vec2 size = m_Canvas.GetSize();
        if (size.x < 1.0f || size.y < 1.0f || !ImGui::BeginDragDropTarget()) return;

        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(AssetPayloadType))
        {
            const auto asset = ReadAssetPayload(payload);
            if (asset && (asset->Type == AssetType::Prefab || asset->Type == AssetType::Model))
            {
                const glm::vec2 world = ViewportToPlane(m_Canvas.ToViewport(ImGui::GetIO().MousePos))
                                            .value_or(glm::vec2(m_Camera3D.GetPivot()));

                if (asset->Type == AssetType::Prefab)
                    GetContext().InstantiatePrefab(UUID(asset->Handle), {}, world);
                else
                    GetContext().InstantiateModel(UUID(asset->Handle), {}, world);
            }
        }

        ImGui::EndDragDropTarget();
    }

    void ScenePanel::FocusSelection()
    {
        const Selection& selection = GetContext().SelectionContext;
        const Entity primary = selection.GetEntity();
        if (!primary.IsValid()) return;

        if (!Is3D() && primary.HasComponent<RectTransformComponent>() && GetContext().ActiveScene != nullptr)
        {
            const auto layout = SceneUI::FindElement(*GetContext().ActiveScene, m_UIFrame, primary);
            if (!layout) return;

            const GameUI::Rect& bounds = layout->Element.Bounds;
            const glm::vec2 worldSize = bounds.GetSize() * glm::vec2(glm::length(m_UIFrame.AxisX),
                                                                     glm::length(m_UIFrame.AxisY));
            const glm::vec2 viewSize = glm::max(m_Canvas.GetSize(), glm::vec2(1.0f));
            const f32 height = std::max({ worldSize.x * viewSize.y / viewSize.x, worldSize.y, 0.1f });
            m_Camera.Focus(m_UIFrame.ToWorld(bounds.GetCenter()), height * UIFocusPadding);
            return;
        }

        const std::vector<Entity> roots = selection.GetTopLevelEntities();
        if (roots.empty()) return;

        if (Is3D())
        {
            MeshRenderer& meshes = m_Canvas.GetMeshRenderer();
            glm::vec3 boundsMin(std::numeric_limits<f32>::max());
            glm::vec3 boundsMax(std::numeric_limits<f32>::lowest());

            const auto include = [&](const glm::mat4& matrix, const glm::vec3& localMin, const glm::vec3& localMax)
            {
                for (u32 corner = 0; corner < 8; ++corner)
                {
                    const glm::vec3 local{ (corner & 1) != 0 ? localMax.x : localMin.x,
                                           (corner & 2) != 0 ? localMax.y : localMin.y,
                                           (corner & 4) != 0 ? localMax.z : localMin.z };
                    const glm::vec3 point(matrix * glm::vec4(local, 1.0f));
                    boundsMin = glm::min(boundsMin, point);
                    boundsMax = glm::max(boundsMax, point);
                }
            };

            glm::vec3 positionSum(0.0f);
            for (const Entity root : roots)
            {
                positionSum += root.GetWorldTransform().Position;

                ForEachInTree(root, [&](const Entity entity)
                {
                    const TransformComponent world = entity.GetWorldTransform();

                    if (const auto* meshRenderer = entity.TryGetComponent<MeshRendererComponent>())
                    {
                        if (const Ref<Mesh> mesh = SceneRenderer::ResolveMesh(*meshRenderer, meshes))
                            include(world.GetMatrix(), mesh->GetBoundsMin(), mesh->GetBoundsMax());
                    }

                    if (const auto* spriteRenderer = entity.TryGetComponent<SpriteRendererComponent>())
                        include(spriteRenderer->GetWorldMatrix(world), glm::vec3(-0.5f, -0.5f, 0.0f),
                                                                       glm::vec3(0.5f, 0.5f, 0.0f));
                });
            }

            if (boundsMin.x > boundsMax.x)
                m_Camera3D.Focus(positionSum / static_cast<f32>(roots.size()), 1.0f);
            else
                m_Camera3D.Focus((boundsMin + boundsMax) * 0.5f,
                                 glm::length(boundsMax - boundsMin) * 0.5f * FocusPadding3D);
            return;
        }

        glm::vec2 boundsMin(std::numeric_limits<f32>::max());
        glm::vec2 boundsMax(std::numeric_limits<f32>::lowest());
        for (const Entity root : roots)
        {
            const TransformComponent transform = root.GetWorldTransform();
            const glm::vec2 halfExtent = glm::max(glm::abs(transform.GetScale2D()), glm::vec2(1.0f)) * 0.5f;
            boundsMin = glm::min(boundsMin, glm::vec2(transform.Position) - halfExtent);
            boundsMax = glm::max(boundsMax, glm::vec2(transform.Position) + halfExtent);
        }

        const glm::vec2 size = boundsMax - boundsMin;
        const glm::vec2 viewSize = glm::max(m_Canvas.GetSize(), glm::vec2(1.0f));
        const f32 height = std::max(size.x * viewSize.y / viewSize.x, size.y);
        const f32 padding = roots.size() > 1 ? MultiFocusPadding : FocusPadding;
        m_Camera.Focus((boundsMin + boundsMax) * 0.5f, height * padding);
    }

    void ScenePanel::SetViewMode(const SceneViewMode mode)
    {
        if (mode == m_ViewMode) return;

        if (mode == SceneViewMode::View3D)
        {
            const glm::vec2 min = m_Camera.GetVisibleMin();
            const glm::vec2 max = m_Camera.GetVisibleMax();
            m_Camera3D.MatchView2D((min + max) * 0.5f, (max.y - min.y) * 0.5f);
        } else
            m_Camera.Focus(glm::vec2(m_Camera3D.GetPivot()), m_Camera3D.GetHalfHeightAtPivot() * 2.0f);

        m_ViewMode = mode;
        m_Navigation = Navigation3D::None;
        m_Panning = false;
    }

    std::optional<glm::vec2> ScenePanel::ViewportToPlane(const glm::vec2& viewportPoint) const
    {
        if (!Is3D())
            return m_Camera.ViewportToWorld(viewportPoint);

        if (const std::optional<glm::vec3> hit = IntersectPlaneZ(m_Camera3D.ViewportToRay(viewportPoint), 0.0f, true))
            return glm::vec2(*hit);

        return std::nullopt;
    }

    SceneGizmos::GizmoView ScenePanel::MakeGizmoView() const
    {
        if (Is3D())
        {
            return {
                .VisibleMin         = glm::vec2(-UnboundedView),
                .VisibleMax         = glm::vec2(UnboundedView),
                .WorldUnitsPerPixel = m_Camera3D.GetWorldUnitsPerPixel()
            };
        }

        return {
            .VisibleMin         = m_Camera.GetVisibleMin(),
            .VisibleMax         = m_Camera.GetVisibleMax(),
            .WorldUnitsPerPixel = m_Camera.GetWorldUnitsPerPixel()
        };
    }

    bool ScenePanel::CollectOutline(Scene& scene, const std::span<const Entity> roots, const Camera& camera)
    {
        m_Outline.Begin(camera, glm::uvec2(m_Canvas.GetSize()));

        MeshRenderer& meshes = m_Canvas.GetMeshRenderer();
        bool collected = false;

        for (const Entity root : roots)
        {
            if (!root.IsValid() || root.HasComponent<RectTransformComponent>() || root.HasComponent<CanvasComponent>())
                continue;

            const bool rootActive = root.IsActiveInHierarchy();

            ForEachInTree(root, [&](const Entity entity)
            {
                if (rootActive && !entity.IsActiveInHierarchy()) return;

                const TransformComponent world = entity.GetRenderTransform();

                if (const auto* meshRenderer = entity.TryGetComponent<MeshRendererComponent>())
                {
                    if (const Ref<Mesh> mesh = SceneRenderer::ResolveMesh(*meshRenderer, meshes))
                    {
                        m_Outline.AddMesh(mesh, world.GetMatrix());
                        collected = true;
                    }
                }

                if (const auto* spriteRenderer = entity.TryGetComponent<SpriteRendererComponent>())
                {
                    const Ref<Sprite>& sprite = spriteRenderer->Sprite;
                    m_Outline.AddSprite(sprite ? sprite->GetTexture() : nullptr,
                                        sprite ? sprite->GetUVMin() : glm::vec2(0.0f),
                                        sprite ? sprite->GetUVMax() : glm::vec2(1.0f),
                                        spriteRenderer->GetWorldMatrix(world));
                    collected = true;
                }
            });
        }

        if (collected)
        {
            scene.Each<MeshRendererComponent>([&](const Entity entity, const MeshRendererComponent& component)
            {
                if (!entity.IsActiveInHierarchy()) return;

                if (const Ref<Mesh> mesh = SceneRenderer::ResolveMesh(component, meshes))
                    m_Outline.AddOccluder(mesh, entity.GetRenderTransform().GetMatrix());
            });
        }

        return collected;
    }

    void ScenePanel::DrawToolOverlay()
    {
        const ImVec2 min = m_Canvas.GetScreenMin();
        ImGui::SetCursorScreenPos(ImVec2(min.x + OverlayMargin, min.y + OverlayMargin));

        EditorContext& context = GetContext();
        const EditorIcons& icons = context.Icons;
        TileBrush& brush = context.Brush;
        const bool tilemapSelected = IsTilemapSelected();
        const f32 groupSpacing = ImGui::GetStyle().ItemSpacing.x * 3.0f;

        SceneViewMode mode = m_ViewMode;
        if (EditorUI::ToggleButton("view", mode, ViewModeOptions))
            SetViewMode(mode);
        ImGui::SameLine(0.0f, groupSpacing);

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
            ImGui::SameLine(0.0f, groupSpacing);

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

        ImGui::SameLine(0.0f, groupSpacing);

        const bool spaceApplies = m_Tool == TransformTool::Move || (Is3D() && m_Tool == TransformTool::Rotate);
        ImGui::BeginDisabled(!spaceApplies);
        EditorUI::ToggleButton("space", m_Space, SpaceOptions, SpaceToggleKeyName);
        ImGui::EndDisabled();

        ImGui::SameLine();
        DrawSnapButton();

        ImGui::SameLine();
        EditorUI::ToggleButton("colliders", m_Colliders, ColliderOptions);

        if (!Is3D())
        {
            ImGui::SameLine();
            EditorUI::ToggleButton("ui", m_ShowUI, UIOptions);
        } else
        {
            ImGui::SameLine();
            EditorUI::ToggleButton("cascades", m_ShowCascades, CascadeOptions);

            ImGui::SameLine();
            EditorUI::ToggleButton("aa", m_AntiAliasing, AntiAliasingOptions);

            ImGui::SameLine();
            EditorUI::ToggleButton("motion", m_ShowMotion, MotionOptions);

            ImGui::BeginDisabled(m_Shading != MeshShading::Full);

            ImGui::SameLine();
            EditorUI::ToggleButton("bloom", m_ShowBloom, BloomOptions);

            ImGui::SameLine();
            EditorUI::ToggleButton("occlusion", m_ShowOcclusion, OcclusionOptions);

            ImGui::EndDisabled();
        }

        ImGui::NewLine();
    }

    void ScenePanel::DrawSnapButton()
    {
        if (!m_SnapLoaded)
            LoadSnap();

        if (m_Snap.Always)
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        if (ImGui::Button("Snap"))
            ImGui::OpenPopup("##snap");
        if (m_Snap.Always)
            ImGui::PopStyleColor();

        ImGui::SetItemTooltip(m_Snap.Always ? "Snapping is on, hold Ctrl to move freely"
                                            : "Hold Ctrl to snap; click to change the steps");

        if (!ImGui::BeginPopup("##snap")) return;

        bool changed = ImGui::Checkbox("Always snap", &m_Snap.Always);
        ImGui::SetItemTooltip("Ctrl then turns snapping off instead of on");

        ImGui::SeparatorText("Steps");

        constexpr f32 FieldWidth = 120.0f;
        constexpr ImGuiSliderFlags flags = ImGuiSliderFlags_AlwaysClamp;

        ImGui::SetNextItemWidth(FieldWidth);
        ImGui::DragFloat("Move", &m_Snap.Move, 0.01f, SnapSettings::MinStep, 1000.0f, "%.4g", flags);
        changed |= ImGui::IsItemDeactivatedAfterEdit();

        constexpr std::array<std::pair<const char*, f32>, 4> MovePresets{{
            { "1/32", 1.0f / 32.0f }, { "1/16", 1.0f / 16.0f }, { "0.5", 0.5f }, { "1", 1.0f }
        }};
        for (const auto& [label, step] : MovePresets)
        {
            ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
            if (ImGui::SmallButton(label))
            {
                m_Snap.Move = step;
                changed = true;
            }
        }

        ImGui::SetNextItemWidth(FieldWidth);
        ImGui::DragFloat("Rotate", &m_Snap.RotateDegrees, 0.5f, SnapSettings::MinStep, 360.0f, "%.4g°", flags);
        changed |= ImGui::IsItemDeactivatedAfterEdit();

        ImGui::SetNextItemWidth(FieldWidth);
        ImGui::DragFloat("Scale", &m_Snap.Scale, 0.01f, SnapSettings::MinStep, 100.0f, "%.4g", flags);
        changed |= ImGui::IsItemDeactivatedAfterEdit();

        if (changed)
            SaveSnap();

        ImGui::EndPopup();
    }

    void ScenePanel::LoadSnap()
    {
        m_SnapLoaded = true;

        const nlohmann::json state = EditorState::Read();
        const auto snap = state.find("snap");
        if (snap == state.end() || !snap->is_object()) return;

        try
        {
            m_Snap.Move = std::max(snap->value("move", m_Snap.Move), SnapSettings::MinStep);
            m_Snap.RotateDegrees = std::max(snap->value("rotate", m_Snap.RotateDegrees), SnapSettings::MinStep);
            m_Snap.Scale = std::max(snap->value("scale", m_Snap.Scale), SnapSettings::MinStep);
            m_Snap.Always = snap->value("always", m_Snap.Always);
        } catch (const nlohmann::json::exception& e)
        {
            APP_WARN("The saved snap steps are broken, using the defaults: {}", e.what());
            m_Snap = {};
        }
    }

    void ScenePanel::SaveSnap() const
    {
        const SnapSettings snap = m_Snap;
        EditorState::Update([snap](nlohmann::json& state)
        {
            state["snap"] = {
                { "move",   snap.Move },
                { "rotate", snap.RotateDegrees },
                { "scale",  snap.Scale },
                { "always", snap.Always }
            };
        });
    }

    void ScenePanel::DrawShadingOverlay()
    {
        const ImGuiStyle& style = ImGui::GetStyle();

        f32 width = 0.0f;
        for (const ShadingInfo& info : Shadings)
            width += ImGui::CalcTextSize(info.Name).x + style.FramePadding.x * 2.0f;
        width += style.ItemSpacing.x * 0.5f * static_cast<f32>(Shadings.size() - 1);

        const ImVec2 min = m_Canvas.GetScreenMin();
        const f32 right = min.x + m_Canvas.GetSize().x - OverlayMargin;
        ImGui::SetCursorScreenPos(ImVec2(right - width, min.y + OverlayMargin));

        for (const ShadingInfo& info : Shadings)
        {
            const bool active = m_Shading == info.Shading;
            if (active)
                ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));

            if (ImGui::Button(info.Name))
                m_Shading = info.Shading;

            if (active)
                ImGui::PopStyleColor();

            ImGui::SetItemTooltip("%s", info.Tooltip);
            ImGui::SameLine(0.0f, style.ItemSpacing.x * 0.5f);
        }
        ImGui::NewLine();
    }

    void ScenePanel::DrawParticleOverlay()
    {
        EditorContext& context = GetContext();
        ParticleSystemPreview& preview = context.ParticlePreview;
        if (!preview.IsPreviewing(context.SelectionContext.GetEntity())) return;

        const ImGuiStyle& style = ImGui::GetStyle();
        const auto buttonWidth = [&](const char* label)
        {
            return ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.0f;
        };

        const f32 toggleWidth = std::max(buttonWidth("Pause"), buttonWidth("Play"));
        const f32 timeWidth = ImGui::CalcTextSize("000.00 s").x;
        const f32 width = toggleWidth + buttonWidth("Restart") + buttonWidth("Stop") + timeWidth +
                          style.ItemSpacing.x * 3.0f;

        const ImVec2 min = m_Canvas.GetScreenMin();
        const f32 right = min.x + m_Canvas.GetSize().x - OverlayMargin;
        const f32 bottom = min.y + m_Canvas.GetSize().y - OverlayMargin - ImGui::GetTextLineHeight() - 6.0f;
        ImGui::SetCursorScreenPos(ImVec2(right - width, bottom - ImGui::GetFrameHeight()));

        if (ImGui::Button(preview.IsRunning() ? "Pause" : "Play", ImVec2(toggleWidth, 0.0f)))
            preview.TogglePause();

        ImGui::SameLine();
        if (ImGui::Button("Restart"))
            preview.Restart();
        ImGui::SetItemTooltip("Start the effect over with fresh particles");

        ImGui::SameLine();
        ImGui::BeginDisabled(preview.IsStopped());
        if (ImGui::Button("Stop"))
            preview.Stop();
        ImGui::EndDisabled();

        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%6.2f s", preview.GetTime());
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
            if (Is3D())
            {
                CancelRectDrag();
                return false;
            }
            return DrawRectGizmo(selected);
        }
        CancelRectDrag();

        if (selected.HasComponent<CanvasComponent>())
        {
            m_Drag.reset();
            return false;
        }

        const TransformComponent pivotBefore = selected.GetWorldTransform();
        TransformComponent pivot = pivotBefore;

        const bool snapping = m_Snap.Always != ImGui::GetIO().KeyCtrl;
        const f32 snap = snapping ? m_Snap.For(m_Tool) : 0.0f;

        const GizmoInteraction interaction = Is3D()
            ? TransformGizmo::Manipulate3D(pivot, m_Tool, m_Space, m_Camera3D.GetCamera(), m_Canvas, snap)
            : TransformGizmo::Manipulate(pivot, m_Tool, m_Space, m_Camera, m_Canvas, snap);

        if (interaction.Active && !m_Drag)
            m_Drag = BeginTransformDrag(selected, pivotBefore);

        if (interaction.Changed)
        {
            if (m_Drag)
                ApplyTransformDrag(*m_Drag, pivot);
            else
                selected.SetWorldTransform(pivot);
        }

        if (!interaction.Active && m_Drag)
            CommitDrag();

        return interaction.Hovered || interaction.Active;
    }

    void ScenePanel::CommitDrag()
    {
        const TransformDrag drag = std::move(*m_Drag);
        m_Drag.reset();

        EditorContext& context = GetContext();
        if (context.ActiveScene == nullptr) return;

        const std::string_view tool = GetToolInfo(m_Tool).Name;
        std::vector<Scope<EditorCommand>> commands;

        for (const TransformDrag::Mover& mover : drag.Movers)
        {
            const Entity entity = context.ActiveScene->FindEntityByUUID(mover.EntityId);
            if (!entity.IsValid()) continue;

            const TransformComponent& after = entity.GetComponent<TransformComponent>();
            if (after == mover.Before) continue;

            commands.push_back(MakeScope<ModifyTransformCommand>(*context.ActiveScene, mover.EntityId,
                                                                 std::format("{} '{}'", tool, entity.GetTag()),
                                                                 mover.Before, after));
        }

        if (commands.empty()) return;

        context.History.Record(MakeBatchCommand(std::format("{} {} Entities", tool, commands.size()),
                                                std::move(commands)));
    }

    ScenePanel::TransformDrag ScenePanel::BeginTransformDrag(const Entity pivot,
                                                             const TransformComponent& pivotWorld) const
    {
        TransformDrag drag{ .PivotEntity = pivot.GetUUID(), .PivotStart = pivotWorld };

        for (const Entity entity : GetContext().SelectionContext.GetTopLevelEntities())
        {
            if (entity.HasComponent<RectTransformComponent>() || entity.HasComponent<CanvasComponent>()) continue;

            drag.Movers.push_back({
                .EntityId   = entity.GetUUID(),
                .Before     = entity.GetComponent<TransformComponent>(),
                .StartWorld = entity.GetWorldTransform()
            });
        }

        return drag;
    }

    void ScenePanel::ApplyTransformDrag(const TransformDrag& drag, const TransformComponent& pivotWorld) const
    {
        const Scene& scene = *GetContext().ActiveScene;

        for (const TransformDrag::Mover& mover : drag.Movers)
        {
            const Entity entity = scene.FindEntityByUUID(mover.EntityId);
            if (!entity.IsValid()) continue;

            entity.SetWorldTransform(mover.EntityId == drag.PivotEntity
                                     ? pivotWorld
                                     : FollowPivot(drag.PivotStart, pivotWorld, mover.StartWorld));
        }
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
        return context.IsEditing() && !Is3D() && selected.IsValid() && selected.HasComponent<TilemapComponent>();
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
        const TileTool tool = io.KeyAlt && !m_TileStroke ? TileTool::Pick : brush.Tool;
        const bool erasing = m_TileStroke ? m_TileStroke->Erasing
                                          : tool == TileTool::Erase || (io.KeyShift && tool != TileTool::Pick);

        const bool overCanvas = m_Canvas.IsHovered() && !ImGui::IsAnyItemHovered();
        if (overCanvas || m_TileStroke)
            DrawTileCursor(tilemap, world, cell, tool, erasing);

        if (tool == TileTool::Pick)
        {
            if (overCanvas && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                if (const TileRef picked = tilemap.GetTile(cell); picked.IsSet())
                {
                    brush.SetSingle(picked.Tileset, picked.Tile);
                    brush.Tool = TileTool::Paint;
                }
            }
            return true;
        }

        if (overCanvas && !m_TileStroke && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            m_TileStroke = TileStroke{
                .EntityId = selected.GetUUID(),
                .Before   = SceneSerializer::SerializeEntity(selected),
                .Origin   = cell,
                .Erasing  = erasing
            };

            if (tool == TileTool::FloodFill)
            {
                const Result<bool> filled = TilemapEditing::FloodFill(tilemap, brush.ToPattern(erasing), cell);
                if (!filled)
                    APP_WARN("Cannot fill from cell {}, {}: {}", cell.x, cell.y, filled.error());

                m_TileStroke->Changed = filled && *filled;
                FinishTileStroke();
                return true;
            }
        }

        if (!m_TileStroke) return true;

        const TilePattern pattern = brush.ToPattern(m_TileStroke->Erasing);

        if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            if (tool == TileTool::BoxFill)
            {
                m_TileStroke->LastCell = cell;
                return true;
            }

            ForEachCellOnLine(m_TileStroke->LastCell.value_or(cell), cell, [&](const glm::ivec2 target)
            {
                if (TilemapEditing::Stamp(tilemap, pattern, target, m_TileStroke->Origin))
                    m_TileStroke->Changed = true;
            });
            m_TileStroke->LastCell = cell;
            return true;
        }

        if (tool == TileTool::BoxFill && m_TileStroke->LastCell &&
            TilemapEditing::FillRect(tilemap, pattern, m_TileStroke->Origin, *m_TileStroke->LastCell))
            m_TileStroke->Changed = true;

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
                                    const glm::ivec2 cell, const TileTool tool, const bool erasing) const
    {
        const TileBrush& brush = GetContext().Brush;

        glm::ivec2 first = cell;
        glm::ivec2 last = cell;
        glm::ivec2 anchor = cell;

        if (tool == TileTool::Paint || tool == TileTool::Erase)
        {
            last = cell + brush.Size - 1;
            anchor = m_TileStroke ? m_TileStroke->Origin : cell;
        } else if (tool == TileTool::BoxFill && m_TileStroke)
        {
            first = glm::min(m_TileStroke->Origin, cell);
            last = glm::max(m_TileStroke->Origin, cell);
            anchor = first;
        }

        const auto toScreen = [&](const glm::vec2 local)
        {
            return SceneUI::ToScreen(LocalToWorld(world, local), m_Camera, m_Canvas);
        };

        const auto cornersOf = [&](const glm::ivec2 min, const glm::ivec2 maxExclusive)
        {
            const glm::vec2 low = glm::vec2(min) * tilemap.CellSize;
            const glm::vec2 high = glm::vec2(maxExclusive) * tilemap.CellSize;
            return std::array<ImVec2, 4>{ toScreen(low), toScreen({ high.x, low.y }), toScreen(high),
                                          toScreen({ low.x, high.y }) };
        };

        ImDrawList& drawList = *ImGui::GetWindowDrawList();

        const glm::ivec2 extent = last - first + 1;
        const bool ghosts = !erasing && tool != TileTool::Pick && tool != TileTool::FloodFill
                         && extent.x * extent.y <= MaxGhostCells;

        if (ghosts)
        {
            const TilePattern pattern = brush.ToPattern(false);
            for (i32 y = first.y; y <= last.y; ++y)
            {
                for (i32 x = first.x; x <= last.x; ++x)
                {
                    const glm::ivec2 target{ x, y };
                    const std::optional<TileRef> tile = pattern.At(target - anchor);
                    if (!tile) continue;

                    const Ref<Sprite> sprite = ResolveTileSprite(*tile);
                    if (!sprite) continue;

                    const glm::vec2 uvMin = sprite->GetUVMin();
                    const glm::vec2 uvMax = sprite->GetUVMax();
                    UI::DrawImageQuad(drawList, sprite->GetTexture(), cornersOf(target, target + 1),
                                      { ImVec2(uvMin.x, uvMax.y), ImVec2(uvMax.x, uvMax.y),
                                        ImVec2(uvMax.x, uvMin.y), ImVec2(uvMin.x, uvMin.y) },
                                      IM_COL32(255, 255, 255, 150));
                }
            }
        }

        const ImU32 color = erasing                ? IM_COL32(255, 90, 90, 255)
                          : tool == TileTool::Pick ? IM_COL32(110, 190, 255, 255)
                                                   : IM_COL32(255, 255, 255, 220);

        const std::array<ImVec2, 4> outline = cornersOf(first, last + 1);
        drawList.AddPolyline(outline.data(), static_cast<i32>(outline.size()), color, ImDrawFlags_Closed, 1.5f);
    }

    void ScenePanel::DrawStatusOverlay() const
    {
        std::string text = Is3D() ? std::format("Fly speed {:.1f}", m_Camera3D.GetSpeed())
                                  : std::format("Zoom {:.0f}%", m_Camera.GetZoom() * 100.0f);

        if (m_Canvas.IsHovered())
        {
            if (const std::optional<glm::vec2> world = ViewportToPlane(m_Canvas.ToViewport(ImGui::GetIO().MousePos)))
            {
                text = std::format("X {:.2f}   Y {:.2f}   {}", world->x, world->y, text);

                if (IsTilemapSelected())
                {
                    const Entity selected = GetContext().SelectionContext.GetEntity();
                    const glm::ivec2 cell = selected.GetComponent<TilemapComponent>()
                                                    .LocalToCell(WorldToLocal(selected.GetWorldTransform(), *world));
                    text = std::format("Cell {}, {}   {}", cell.x, cell.y, text);
                }
            }
        }

        const ImVec2 min = m_Canvas.GetScreenMin();
        const ImVec2 position{ min.x + 8.0f, min.y + m_Canvas.GetSize().y - ImGui::GetTextLineHeight() - 6.0f };
        ImGui::GetWindowDrawList()->AddText(position, ImGui::GetColorU32(ImGuiCol_TextDisabled), text.c_str());
    }

    void ScenePanel::DrawListenerIcons() const
    {
        Scene* scene = GetContext().ActiveScene;
        if (scene == nullptr) return;

        const Camera& camera = Is3D() ? m_Camera3D.GetCamera() : m_Camera.GetCamera();
        const glm::mat4& viewProjection = camera.GetViewProjection();
        const glm::vec2 size = m_Canvas.GetSize();
        const ImVec2 origin = m_Canvas.GetScreenMin();

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        const f32 fontSize = ImGui::GetFontSize() * 1.5f;
        const char* glyph = EditorIcons::Glyph(EditorIcon::ComponentAudioListener);
        const ImVec2 glyphSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, glyph);
        const ImU32 color = ImGui::GetColorU32(ImGuiCol_Text, 0.85f);

        scene->Each<AudioListenerComponent>([&](const Entity entity, const AudioListenerComponent&)
        {
            if (!entity.IsActiveInHierarchy()) return;

            const glm::vec4 clip = viewProjection * glm::vec4(entity.GetWorldTransform().Position, 1.0f);
            if (clip.w <= 0.0f) return;

            const glm::vec2 ndc = glm::vec2(clip) / clip.w;
            if (std::abs(ndc.x) > 1.0f || std::abs(ndc.y) > 1.0f) return;

            const ImVec2 center{ origin.x + (ndc.x * 0.5f + 0.5f) * size.x,
                                 origin.y + (ndc.y * 0.5f + 0.5f) * size.y };
            drawList->AddText(font, fontSize, { center.x - glyphSize.x * 0.5f, center.y - glyphSize.y * 0.5f },
                              color, glyph);
        });
    }
}
