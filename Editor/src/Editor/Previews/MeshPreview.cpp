#include "Editor/Previews/MeshPreview.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Assets/AssetManager.h>

#include <imgui.h>
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace ByteForge
{
    namespace
    {
        constexpr f32 MaxPitch   = 1.4835298f; // 85 degrees
        constexpr f32 OrbitSpeed = 0.01f;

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

    void MeshPreview::Draw(const AssetMetadata& metadata)
    {
        m_DrawnFrame = ImGui::GetFrameCount();

        if (const std::optional<UUID> model = PreviewScene::FindModel(metadata);
            model && !AssetManager::IsModelLoaded(*model))
        {
            AssetManager::PrefetchModel(*model);
            m_Preview.reset();
            m_Key = UUID(0);
            ImGui::TextDisabled("Loading the model...");
            return;
        }

        const bool material = metadata.Type == AssetType::Material;
        m_Content = 0;

        if (material)
        {
            const Ref<MaterialAsset> asset = AssetManager::Load<MaterialAsset>(metadata.Handle);
            if (const Ref<ShaderAsset> shader = asset->GetShader(); shader && shader->GetDomain() == ShaderDomain::Sprite)
            {
                m_Preview.reset();
                m_Key = UUID(0);
                ImGui::TextDisabled("Sprite materials have no 3D preview");
                return;
            }

            m_Content = asset->GetRevision();

            ImGui::SetNextItemWidth(110.0f);
            EditorUI::EnumCombo<PrimitiveShape>("##shape", m_MaterialShape, magic_enum::enum_values<PrimitiveShape>());
            ImGui::SameLine();
        }

        const u64 build = material ? static_cast<u64>(m_MaterialShape) : 0;
        if (metadata.Handle != m_Key || build != m_Build)
        {
            m_Key = metadata.Handle;
            m_Build = build;
            Rebuild(metadata);
        }

        if (ImGui::Button("Reset View"))
            ResetView();
        ImGui::SetItemTooltip("Drag to orbit, scroll to zoom, double-click to reset");

        if (!m_Error.empty())
        {
            EditorUI::ErrorText("%s", m_Error.c_str());
            return;
        }
        if (!m_Preview || m_Preview->IsEmpty())
        {
            ImGui::TextDisabled("No 3D meshes to show");
            return;
        }

        const bool showStats = !material;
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
            m_Preview.reset();
            m_Key = UUID(0);
            m_RenderedKey = UUID(0);
            return;
        }

        if (!m_Preview || m_Preview->IsEmpty() || !m_Canvas || m_Size.x < 1.0f || m_Size.y < 1.0f)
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

        m_Preview->PlaceCamera(m_Camera, m_Yaw, m_Pitch, m_Zoom, m_Size.x / std::max(m_Size.y, 1.0f));

        Scene& scene = m_Preview->GetScene();
        m_Canvas->Render(TonemapSettings{},
            [&](MeshRenderer& meshes) { m_SceneRenderer.PrepareRendering(scene, meshes, m_Camera); },
            [&](MeshRenderer& meshes) { m_SceneRenderer.RenderMeshes(scene, meshes, m_Camera, true); },
            [](Renderer2D&, LineRenderer&) {});

        m_RenderedKey = m_Key;
    }

    void MeshPreview::Rebuild(const AssetMetadata& metadata)
    {
        m_Error.clear();
        m_RenderedKey = UUID(0);

        Result<Scope<PreviewScene>> preview = PreviewScene::Create(metadata, m_MaterialShape);
        if (!preview)
        {
            m_Preview.reset();
            m_Error = preview.error();
            return;
        }

        m_Preview = std::move(*preview);
        ResetView();
    }

    void MeshPreview::ResetView()
    {
        m_Yaw = PreviewScene::DefaultYaw;
        m_Pitch = PreviewScene::DefaultPitch;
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

    void MeshPreview::DrawStats() const
    {
        const PreviewScene::Stats& stats = m_Preview->GetStats();
        ImGui::TextDisabled("%zu meshes  |  %zu submeshes  |  %s vertices  |  %s triangles  |  %zu materials  |  "
                            "%.2f x %.2f x %.2f m",
                            stats.Meshes, stats.Submeshes, GroupDigits(stats.Vertices).c_str(),
                            GroupDigits(stats.Triangles).c_str(), stats.Materials,
                            stats.Size.x, stats.Size.y, stats.Size.z);
    }
}
