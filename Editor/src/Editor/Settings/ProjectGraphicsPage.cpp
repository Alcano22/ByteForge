#include "Editor/Settings/ProjectGraphicsPage.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Core/FileSystem.h>
#include <Engine/Core/Log.h>
#include <Engine/Project/Project.h>
#include <Engine/Project/ProjectSettings.h>

#include <imgui.h>

#include <array>
#include <format>
#include <span>
#include <string>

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

        constexpr ImGuiSliderFlags clamp = ImGuiSliderFlags_AlwaysClamp;
        bool changed = false;

        ImGui::SeparatorText("Display");

        changed |= ImGui::Checkbox("VSync", &m_VSync);
        ImGui::SetItemTooltip("Wait for the monitor's refresh in the exported game. Off presents as fast as possible, "
                              "without tearing where the driver supports mailbox. The editor always uses vsync");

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

        const f64 sun = static_cast<f64>(m_Shadows.Resolution) * m_Shadows.Resolution * m_Shadows.CascadeCount;
        const f64 atlas = static_cast<f64>(m_Shadows.LocalResolution) * m_Shadows.LocalResolution;
        ImGui::TextDisabled("%.0f MB of shadow maps per view", (sun + atlas) * 4.0 / (1024.0 * 1024.0));

        if (changed)
            m_Dirty = true;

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

    void ProjectGraphicsPage::Reload(EditorContext& context)
    {
        m_Error.clear();

        const Project& project = Project::GetActive();
        ProjectSettings settings = project.MakeDefaultSettings();

        if (Result<ProjectSettings> loaded = project.LoadSettings())
            settings = std::move(*loaded);
        else
            m_Error = std::format("{} (applying will replace the file)", loaded.error());

        m_Shadows = settings.Shadows.Sanitized();
        m_VSync = settings.VSync;
        context.ProjectShadows = m_Shadows;

        m_FileTime = ReadFileTime();
        m_Loaded = true;
        m_Dirty = false;
    }

    void ProjectGraphicsPage::Apply(EditorContext& context)
    {
        const Project& project = Project::GetActive();
        ProjectSettings settings = project.LoadSettings().value_or(project.MakeDefaultSettings());
        settings.Shadows = m_Shadows.Sanitized();
        settings.VSync = m_VSync;

        if (const auto saved = settings.Save(GetFile()); !saved)
        {
            APP_ERROR("Could not write project file: {}", saved.error());
            return;
        }

        context.ProjectShadows = settings.Shadows;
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
