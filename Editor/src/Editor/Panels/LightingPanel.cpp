#include "Editor/Panels/LightingPanel.h"
#include "Editor/Commands/EnvironmentCommand.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Scene/Scene.h>
#include <Engine/Assets/AssetManager.h>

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

    bool LightingPanel::DrawEnvironment(EnvironmentSettings& environment) const
    {
        constexpr ImGuiColorEditFlags hdr = ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float;
        constexpr ImGuiSliderFlags clamp = ImGuiSliderFlags_AlwaysClamp;

        ImGui::SeparatorText("Environment");

        bool changed = EditorUI::EnumCombo<EnvironmentMode>("Source", environment.Mode,
                                                            magic_enum::enum_values<EnvironmentMode>());
        ImGui::SetItemTooltip("Lights every mesh from all sides; cameras with Background = Skybox show it");

        switch (environment.Mode)
        {
            case EnvironmentMode::Color:
                changed |= ImGui::ColorEdit3("Color", glm::value_ptr(environment.Color), hdr);
                ImGui::SetItemTooltip("The same light from every direction");
                break;

            case EnvironmentMode::Procedural:
            {
                ProceduralSkySettings& sky = environment.Sky;
                changed |= ImGui::ColorEdit3("Sky", glm::value_ptr(sky.SkyColor), hdr);
                changed |= ImGui::ColorEdit3("Horizon", glm::value_ptr(sky.HorizonColor), hdr);
                changed |= ImGui::ColorEdit3("Ground", glm::value_ptr(sky.GroundColor), hdr);
                changed |= ImGui::DragFloat("Sun Size", &sky.SunSize, 0.05f, 0.0f, MaxSunSize, "%.1f deg", clamp);
                ImGui::SetItemTooltip("Disc around the brightest Directional Light, 0 hides it; it only shows in the skybox");
                break;
            }

            case EnvironmentMode::Hdri:
            {
                changed |= EditorUI::AssetReferenceField("Map", AssetType::EnvironmentMap, environment.Map,
                                                         GetContext().SelectionContext, "None");
                ImGui::SetItemTooltip("An equirectangular .hdr image, e.g. from Poly Haven");

                changed |= ImGui::DragFloat("Rotation", &environment.Rotation, 0.5f, -180.0f, 180.0f,
                                            "%.1f deg", clamp);
                ImGui::SetItemTooltip("Turns the image around the up axis, e.g. to line its sun up with your light");

                if (!environment.Map.IsSet())
                    ImGui::TextDisabled("Without a map the environment is black");
                else
                {
                    switch (AssetManager::LoadEnvironmentMap(environment.Map)->GetState())
                    {
                        case AssetLoadState::Loading:
                            ImGui::TextDisabled("Loading...");
                            break;
                        case AssetLoadState::Failed:
                            EditorUI::ErrorTextWrapped("The map could not be loaded, see the console");
                            break;
                        case AssetLoadState::Loaded:
                            break;
                    }
                }
                break;
            }
        }

        changed |= ImGui::DragFloat("Intensity", &environment.Intensity, 0.01f, 0.0f, 16.0f, "%.2f", clamp);
        ImGui::SetItemTooltip("Multiplies the ambient light and the skybox");

        ImGui::SeparatorText("Ambient Occlusion");
        AmbientOcclusionSettings& occlusion = environment.AmbientOcclusion;

        changed |= ImGui::Checkbox("Enabled##AO", &occlusion.Enabled);
        ImGui::SetItemTooltip("Darkens ambient light in corners, gaps and under objects, computed in screen space");

        ImGui::BeginDisabled(!occlusion.Enabled);
        changed |= ImGui::DragFloat("Radius##AO", &occlusion.Radius, 0.01f, MinAmbientOcclusionRadius,
                                    MaxAmbientOcclusionRadius, "%.2f m", clamp);
        ImGui::SetItemTooltip("How far around a point other geometry counts as occluding it");
        changed |= ImGui::SliderFloat("Intensity##AO", &occlusion.Intensity, 0.0f, MaxAmbientOcclusionIntensity,
                                      "%.2f", clamp);
        ImGui::SetItemTooltip("1 is physically based, higher exaggerates the darkening");
        changed |= ImGui::Checkbox("Half Resolution##AO", &occlusion.HalfResolution);
        ImGui::SetItemTooltip("Computes AO at half width and height: about four times cheaper, slightly softer");
        changed |= ImGui::Checkbox("Specular Occlusion##AO", &occlusion.SpecularOcclusion);
        ImGui::SetItemTooltip("Also dims reflections of the environment in occluded spots");
        ImGui::EndDisabled();

        return changed;
    }
}
