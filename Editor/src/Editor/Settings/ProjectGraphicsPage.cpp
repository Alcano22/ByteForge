#include "Editor/Settings/ProjectGraphicsPage.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/RenderPipeline.h>
#include <Engine/Core/FileSystem.h>
#include <Engine/Core/Log.h>
#include <Engine/Project/Project.h>
#include <Engine/Project/ProjectSettings.h>

#include <imgui.h>

#include <array>
#include <format>
#include <span>
#include <string>
#include <system_error>

namespace ByteForge
{
    void ProjectGraphicsPage::Draw(EditorContext& context)
    {
        if (!m_Dirty && (!m_Loaded || ReadFileTime() != m_FileTime))
            Reload(context);

        if (!m_Error.empty())
        {
            EditorUI::ErrorTextWrapped("%s", m_Error.c_str());
            ImGui::Separator();
        }

        ImGui::SeparatorText("Display");

        if (ImGui::Checkbox("VSync", &m_VSync))
            m_Dirty = true;
        ImGui::SetItemTooltip("Wait for the monitor's refresh in the exported game. Off presents as fast as possible, "
                              "without tearing where the driver supports mailbox. The editor always uses vsync");

        ImGui::SeparatorText("Render Pipeline");

        if (EditorUI::AssetReferenceField("Render Pipeline", AssetType::RenderPipeline, m_RenderPipeline,
                                          context.SelectionContext, "Built-in defaults"))
            m_Dirty = true;
        ImGui::SetItemTooltip("Decides which rendering features the game may use and what they may cost");

        if (m_RenderPipeline.IsSet())
        {
            ImGui::TextDisabled("Shadows, ambient occlusion, reflections and post-processing come from this asset.");
            if (ImGui::Button("Edit in Inspector"))
                context.SelectionContext.SelectAsset(m_RenderPipeline);
        } else
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("Without an asset every feature is on with the built-in defaults, and the shadows "
                               "below apply.");
            ImGui::PopStyleColor();

            if (ImGui::Button("Create from current settings"))
                CreatePipelineAsset(context);
            ImGui::SetItemTooltip("Creates a render pipeline asset with these shadow settings and assigns it");

            DrawLegacyShadows();
        }

        ImGui::Separator();

        ImGui::BeginDisabled(!m_Dirty);
        if (ImGui::Button("Apply"))
            Apply(context);
        ImGui::SameLine();
        if (ImGui::Button("Revert"))
            Reload(context);
        ImGui::EndDisabled();

        if (m_Dirty)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("Unsaved changes");
        }
    }

    void ProjectGraphicsPage::DrawLegacyShadows()
    {
        constexpr ImGuiSliderFlags clamp = ImGuiSliderFlags_AlwaysClamp;
        bool changed = false;

        ImGui::SeparatorText("Shadows");

        changed |= ImGui::DragFloat("Distance", &m_Shadows.Distance, 0.5f, ShadowSettings::MinDistance,
                                    ShadowSettings::MaxDistance, "%.1f m", clamp);
        ImGui::SetItemTooltip("How far from the camera shadows are drawn; shorter is sharper");

        auto cascades = static_cast<i32>(m_Shadows.CascadeCount);
        if (ImGui::SliderInt("Cascades", &cascades, 1, static_cast<i32>(ShadowSettings::MaxCascades), "%d", clamp))
        {
            m_Shadows.CascadeCount = static_cast<u32>(cascades);
            changed = true;
        }
        ImGui::SetItemTooltip("More cascades keep shadows sharp close to the camera and far away, each costs a pass");

        const auto resolutionCombo = [&changed](const char* label, u32& value, const std::span<const u32> options)
        {
            const std::string preview = std::to_string(value);
            if (!ImGui::BeginCombo(label, preview.c_str())) return;

            for (const u32 option : options)
            {
                if (ImGui::Selectable(std::to_string(option).c_str(), option == value))
                {
                    changed |= option != value;
                    value = option;
                }
            }
            ImGui::EndCombo();
        };

        constexpr std::array<u32, 5> sunResolutions{ 512, 1024, 2048, 4096, 8192 };
        resolutionCombo("Resolution", m_Shadows.Resolution, sunResolutions);
        ImGui::SetItemTooltip("Size of each sun shadow cascade");

        constexpr std::array<u32, 4> atlasResolutions{ 1024, 2048, 4096, 8192 };
        resolutionCombo("Light Atlas", m_Shadows.LocalResolution, atlasResolutions);
        ImGui::SetItemTooltip("Size of the atlas that spot and point light shadows share; the lights nearest to "
                              "the camera get the largest part of it");

        if (changed)
            m_Dirty = true;
    }

    void ProjectGraphicsPage::CreatePipelineAsset(EditorContext& context)
    {
        fs::path path = fs::path("Render Pipeline") += RenderPipelineExtension;
        std::error_code error;
        for (u32 i = 2; fs::exists(AssetRegistry::GetAssetRoot() / path, error); ++i)
            path = std::format("Render Pipeline {}{}", i, RenderPipelineExtension);

        const Result<UUID> created = AssetManager::Create<RenderPipelineAsset>(path);
        if (!created)
        {
            APP_ERROR("Cannot create '{}': {}", ToGenericUtf8(path), created.error());
            return;
        }

        RenderPipelineData data;
        data.Shadows.Quality = m_Shadows.Sanitized();
        AssetManager::Set<RenderPipelineAsset>(*created, data);
        AssetManager::Save<RenderPipelineAsset>(*created);

        m_RenderPipeline = *created;
        Apply(context);
        context.SelectionContext.SelectAsset(*created);
    }

    void ProjectGraphicsPage::Reload(EditorContext& context)
    {
        m_Error.clear();

        const Project& project = Project::GetActive();
        ProjectSettings settings = project.MakeDefaultSettings();

        if (Result<ProjectSettings> loaded = project.LoadSettings())
            settings = std::move(*loaded);
        else
            m_Error = std::format("{} (applying will replace the file)", loaded.error());

        m_VSync = settings.VSync;
        m_RenderPipeline = settings.RenderPipeline;
        m_Shadows = settings.Shadows.Sanitized();

        context.ProjectRenderPipeline = m_RenderPipeline;
        context.LegacyShadows = m_Shadows;

        m_FileTime = ReadFileTime();
        m_Loaded = true;
        m_Dirty = false;
    }

    void ProjectGraphicsPage::Apply(EditorContext& context)
    {
        const Project& project = Project::GetActive();
        ProjectSettings settings = project.LoadSettings().value_or(project.MakeDefaultSettings());
        settings.VSync = m_VSync;
        settings.RenderPipeline = m_RenderPipeline;
        settings.Shadows = m_Shadows.Sanitized();

        if (const auto saved = settings.Save(GetFile()); !saved)
        {
            APP_ERROR("Could not write project file: {}", saved.error());
            return;
        }

        context.ProjectRenderPipeline = settings.RenderPipeline;
        context.LegacyShadows = settings.Shadows;
        APP_INFO("Graphics settings saved");

        m_Error.clear();
        m_FileTime = ReadFileTime();
        m_Dirty = false;
    }

    fs::path ProjectGraphicsPage::GetFile() { return Project::GetActive().GetProjectFile(); }

    fs::file_time_type ProjectGraphicsPage::ReadFileTime()
    {
        return GetLastWriteTime(GetFile()).value_or(fs::file_time_type::min());
    }
}
