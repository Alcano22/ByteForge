#include "Editor/Panels/LightingPanel.h"
#include "Editor/Commands/EnvironmentCommand.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Scene/Scene.h>

#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <magic_enum/magic_enum.hpp>

namespace ByteForge
{
    void LightingPanel::OnImGuiRender()
    {
        if (!m_Open) return;

        if (ImGui::Begin(GetName().c_str(), &m_Open))
        {
            Scene* scene = GetContext().ActiveScene;
            if (scene == nullptr)
                ImGui::TextDisabled("No scene is open");
            else
            {
                EnvironmentSettings& environment = scene->GetEnvironment();

                if (scene != m_Scene || !m_Pending)
                {
                    m_Scene = scene;
                    m_Before = environment;
                    m_Pending = false;
                }

                m_Pending |= DrawEnvironment(environment);

                if (m_Pending && !ImGui::IsAnyItemActive())
                {
                    if (!scene->IsRunning() && environment != m_Before)
                        GetContext().History.Record(MakeScope<EnvironmentCommand>(*scene, m_Before, environment));

                    m_Before = environment;
                    m_Pending = false;
                }
            }
        }
        ImGui::End();
    }

    bool LightingPanel::DrawEnvironment(EnvironmentSettings& environment)
    {
        constexpr ImGuiColorEditFlags hdr = ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float;
        constexpr ImGuiSliderFlags clamp = ImGuiSliderFlags_AlwaysClamp;

        ImGui::SeparatorText("Environment");

        bool changed = EditorUI::EnumCombo<EnvironmentMode>("Source", environment.Mode,
                                                            magic_enum::enum_values<EnvironmentMode>());
        ImGui::SetItemTooltip("Lights every mesh from all sides; cameras with Background = Skybox show it");

        if (environment.Mode == EnvironmentMode::Color)
        {
            changed |= ImGui::ColorEdit3("Color", glm::value_ptr(environment.Color), hdr);
            ImGui::SetItemTooltip("The same light from every direction");
        } else
        {
            ProceduralSkySettings& sky = environment.Sky;
            changed |= ImGui::ColorEdit3("Sky", glm::value_ptr(sky.SkyColor), hdr);
            changed |= ImGui::ColorEdit3("Horizon", glm::value_ptr(sky.HorizonColor), hdr);
            changed |= ImGui::ColorEdit3("Ground", glm::value_ptr(sky.GroundColor), hdr);
            changed |= ImGui::DragFloat("Sun Size", &sky.SunSize, 0.05f, 0.0f, MaxSunSize, "%.1f deg", clamp);
            ImGui::SetItemTooltip("Disc around the brightest Directional Light, 0 hides it; it only shows in the skybox");
        }

        changed |= ImGui::DragFloat("Intensity", &environment.Intensity, 0.01f, 0.0f, 16.0f, "%.2f", clamp);
        ImGui::SetItemTooltip("Multiplies the ambient light and the skybox");

        return changed;
    }
}
