#include "Editor/Previews/MeshPreview.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/Model.h>
#include <Engine/Assets/Prefab.h>
#include <Engine/Math/AABB.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>

#include <glm/gtc/quaternion.hpp>
#include <imgui.h>
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <unordered_set>

namespace ByteForge
{
    namespace
    {
        constexpr f32 DefaultYaw   = 0.6108652f; // 35 degrees
        constexpr f32 DefaultPitch = 0.3490659f; // 20 degrees
        constexpr f32 MaxPitch     = 1.4835298f; // 85 degrees
        constexpr f32 OrbitSpeed   = 0.01f;

        constexpr f32 MinZoom  = 0.25f;
        constexpr f32 MaxZoom  = 6.0f;
        constexpr f32 ZoomStep = 0.9f;

        constexpr u32 SettleFrames    = 60;
        constexpr u32 RefreshInterval = 30;

        std::string GroupDigits(const u64 value)
        {
            std::string digits = std::to_string(value);
            for (auto i = static_cast<isize>(digits.size()) - 3; i > 0; i -= 3)
                digits.insert(static_cast<usize>(i), ",");
            return digits;
        }
    }

    void MeshPreview::DrawModel(const UUID model)
    {
        Draw(model, 0, 0, true, [model](Scene& scene) -> Result<void>
        {
            const Ref<const ModelData> data = AssetManager::LoadModel(model);
            if (!data || data->Nodes.empty())
                return Unexpected("This model has nothing to show");

            CreateModelEntities(scene, model, *data, "Model");
            return {};
        });
    }

    void MeshPreview::DrawMesh(const UUID mesh)
    {
        Draw(mesh, 0, 0, true, [mesh](Scene& scene) -> Result<void>
        {
            scene.CreateEntity("Mesh").AddComponent<MeshRendererComponent>().Mesh = mesh;
            return {};
        });
    }

    void MeshPreview::DrawMaterial(const UUID material)
    {
        const Ref<MaterialAsset> asset = AssetManager::LoadMaterial(material);
        if (const Ref<ShaderAsset>& shader = asset->GetShader(); shader && shader->GetDomain() == ShaderDomain::Sprite)
        {
            ImGui::TextDisabled("Sprite materials have no 3D preview");
            return;
        }

        ImGui::SetNextItemWidth(110.0f);
        EditorUI::EnumCombo<PrimitiveShape>("##shape", m_MaterialShape, magic_enum::enum_values<PrimitiveShape>());
        ImGui::SameLine();

        const PrimitiveShape shape = m_MaterialShape;
        Draw(material, static_cast<u64>(shape), asset->GetRevision(), false, [material, shape](Scene& scene) -> Result<void>
        {
            auto& renderer = scene.CreateEntity("Material").AddComponent<MeshRendererComponent>();
            renderer.Shape = shape;
            renderer.Materials = { material };
            return {};
        });
    }

    void MeshPreview::DrawPrefab(const UUID prefab)
    {
        Draw(prefab, 0, 0, true, [prefab](Scene& scene) -> Result<void>
        {
            if (const Result<Entity> instance = Prefab::Instantiate(scene, prefab); !instance)
                return Unexpected("Cannot show the prefab: {}", instance.error());

            return {};
        });
    }

    void MeshPreview::Draw(const UUID key, const u64 build, const u64 content,
                           const bool showStats, const Builder& builder)
    {
        m_DrawnFrame = ImGui::GetFrameCount();

        if (key != m_Key || build != m_Build || !m_Scene)
        {
            m_Key = key;
            m_Build = build;
            Rebuild(builder);
        }
        m_Content = content;

        if (ImGui::Button("Reset View"))
            ResetView();
        ImGui::SetItemTooltip("Drag to orbit, scroll to zoom, double-click to reset");

        if (!m_Error.empty())
        {
            EditorUI::ErrorText("%s", m_Error.c_str());
            return;
        }
        if (m_Stats.Meshes == 0)
        {
            ImGui::TextDisabled("No 3D meshes to show");
            return;
        }

        const f32 statsHeight = showStats ? ImGui::GetTextLineHeightWithSpacing() : 0.0f;
        const f32 viewHeight = ImGui::GetContentRegionAvail().y - statsHeight;
        if (viewHeight < 1.0f) return;

        if (!m_Canvas)
            m_Canvas = MakeScope<ViewportCanvas>();

        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        if (ImGui::BeginChild("##view", ImVec2(0.0f, viewHeight), ImGuiChildFlags_None, flags))
        {
            const ImVec2 min = ImGui::GetCursorScreenPos();
            m_Canvas->Draw();
            m_Size = m_Canvas->GetSize();

            if (m_Size.x >= 1.0f && m_Size.y >= 1.0f)
            {
                ImGui::SetCursorScreenPos(min);
                ImGui::InvisibleButton("##orbit", ImVec2(m_Size.x, m_Size.y));
                HandleInput();

                if (m_RenderedKey != m_Key)
                {
                    ImGui::GetWindowDrawList()->AddRectFilled(min, ImVec2(min.x + m_Size.x, min.y + m_Size.y),
                                                              ImGui::GetColorU32(ImGuiCol_FrameBg));
                }
            }
        }
        ImGui::EndChild();

        if (showStats)
            DrawStats();
    }

    void MeshPreview::OnUpdate()
    {
        if (m_DrawnFrame != ImGui::GetFrameCount())
        {
            m_Scene.reset();
            m_Key = UUID(0);
            m_RenderedKey = UUID(0);
            return;
        }

        if (!m_Scene || !m_Canvas || !m_Error.empty() || m_Stats.Meshes == 0 || m_Size.x < 1.0f || m_Size.y < 1.0f)
            return;

        const RenderState state{
            .Key     = m_Key,
            .Content = m_Content,
            .Size    = m_Size,
            .Yaw     = m_Yaw,
            .Pitch   = m_Pitch,
            .Zoom    = m_Zoom
        };
        if (state != m_Rendered)
        {
            m_Rendered = state;
            m_SettleFrames = SettleFrames;
        }

        if (m_SettleFrames == 0 && ++m_IdleFrames < RefreshInterval) return;
        m_IdleFrames = 0;
        if (m_SettleFrames > 0)
            --m_SettleFrames;

        UpdateCamera();

        Scene& scene = *m_Scene;
        m_Canvas->Render(TonemapSettings{},
            [&](MeshRenderer& meshes) { scene.PrepareRendering(meshes, m_Camera); },
            [&](MeshRenderer& meshes) { scene.RenderMeshes(meshes, m_Camera, true); },
            [](Renderer2D&, LineRenderer&) {});

        m_RenderedKey = m_Key;
    }

    void MeshPreview::Rebuild(const Builder& builder)
    {
        m_Scene = MakeScope<Scene>();
        m_Error.clear();
        m_Stats = {};
        m_RenderedKey = UUID(0);

        AddStudioLight(*m_Scene);

        if (const Result<void> built = builder(*m_Scene); !built)
        {
            m_Error = built.error();
            return;
        }

        m_Stats = Measure(*m_Scene, m_Target, m_Radius);
        ResetView();
    }

    void MeshPreview::ResetView()
    {
        m_Yaw = DefaultYaw;
        m_Pitch = DefaultPitch;
        m_Zoom = 1.0f;
    }

    void MeshPreview::HandleInput()
    {
        const ImGuiIO& io = ImGui::GetIO();

        if (ImGui::IsItemActive())
        {
            m_Yaw -= io.MouseDelta.x * OrbitSpeed;
            m_Pitch = std::clamp(m_Pitch + io.MouseDelta.y * OrbitSpeed, -MaxPitch, MaxPitch);
        }

        if (!ImGui::IsItemHovered()) return;

        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            ResetView();

        if (io.MouseWheel != 0.0f)
            m_Zoom = std::clamp(m_Zoom * std::pow(ZoomStep, io.MouseWheel), MinZoom, MaxZoom);
    }

    void MeshPreview::UpdateCamera()
    {
        const f32 distance = m_Radius / std::sin(FieldOfView * 0.5f) * m_Zoom;
        const glm::vec3 direction(std::cos(m_Pitch) * std::sin(m_Yaw), std::sin(m_Pitch),
                                  std::cos(m_Pitch) * std::cos(m_Yaw));

        const f32 nearPlane = std::max({ distance - m_Radius * 1.5f, m_Radius * 0.01f, 0.001f });
        const f32 farPlane = distance + m_Radius * 4.0f;

        m_Camera.SetProjection(FieldOfView, m_Size.x / std::max(m_Size.y, 1.0f), nearPlane, farPlane);
        m_Camera.SetPosition(m_Target + direction * distance);
        m_Camera.LookAt(m_Target);
    }

    void MeshPreview::DrawStats() const
    {
        const Stats& stats = m_Stats;
        ImGui::TextDisabled("%zu meshes  |  %zu submeshes  |  %s vertices  |  %s triangles  |  %zu materials  |  "
                            "%.2f x %.2f x %.2f m",
                            stats.Meshes, stats.Submeshes, GroupDigits(stats.Vertices).c_str(),
                            GroupDigits(stats.Triangles).c_str(), stats.Materials,
                            stats.Size.x, stats.Size.y, stats.Size.z);
    }

    MeshPreview::Stats MeshPreview::Measure(Scene& scene, glm::vec3& center, f32& radius)
    {
        Stats stats;
        std::unordered_set<UUID> materials;

        AABB bounds{ .Min = glm::vec3(std::numeric_limits<f32>::max()),
                     .Max = glm::vec3(std::numeric_limits<f32>::lowest()) };

        scene.Each<MeshRendererComponent>([&](const Entity entity, const MeshRendererComponent& renderer)
        {
            AABB local{ .Min = glm::vec3(-0.5f), .Max = glm::vec3(0.5f) };

            if (renderer.Mesh.IsSet())
            {
                const Ref<Mesh> mesh = AssetManager::LoadMesh(renderer.Mesh);
                if (!mesh) return;

                local = { .Min = mesh->GetBoundsMin(), .Max = mesh->GetBoundsMax() };
                stats.Vertices += mesh->GetVertexCount();
                stats.Triangles += mesh->GetIndexBuffer() ? mesh->GetIndexBuffer()->GetCount() / 3 : 0;
                stats.Submeshes += mesh->GetSubmeshes().size();

                for (const UUID material : AssetManager::GetMeshMaterials(renderer.Mesh))
                {
                    if (material.IsSet())
                        materials.insert(material);
                }
            }

            for (const UUID material : renderer.Materials)
            {
                if (material.IsSet())
                    materials.insert(material);
            }

            ++stats.Meshes;
            const AABB world = TransformBounds(local, entity.GetWorldTransform().GetMatrix());
            bounds.Min = glm::min(bounds.Min, world.Min);
            bounds.Max = glm::max(bounds.Max, world.Max);
        });

        stats.Materials = materials.size();
        if (stats.Meshes == 0)
            return stats;

        stats.Size = bounds.Max - bounds.Min;
        center = (bounds.Min + bounds.Max) * 0.5f;
        radius = std::max(glm::length(stats.Size) * 0.5f, 0.01f);
        return stats;
    }

    void MeshPreview::AddStudioLight(Scene& scene)
    {
        Entity light = scene.CreateEntity("Studio Light");

        const glm::vec3 direction = glm::normalize(glm::vec3(-0.4f, -1.0f, -0.6f));
        light.GetComponent<TransformComponent>().Rotation = glm::quatLookAt(direction, glm::vec3(0.0f, 1.0f, 0.0f));

        auto& component = light.AddComponent<Light3DComponent>();
        component.Type = Light3DType::Directional;
        component.CastShadows = true;
    }
}
