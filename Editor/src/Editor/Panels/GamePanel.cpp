#include "Editor/Panels/GamePanel.h"
#include "Editor/EditorContext.h"

#include <Engine/Core/Application.h>
#include <Engine/Core/GameWindow.h>
#include <Engine/Input/Input.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneCamera.h>
#include <Engine/UI/GameUI.h>

#include <imgui.h>

namespace ByteForge
{
    namespace
    {
        constexpr CameraComponent DefaultCamera;
        constexpr TransformComponent DefaultTransform;

        bool IsAnyMouseButtonDown()
        {
            for (i32 button = 0; button < ImGuiMouseButton_COUNT; ++button)
            {
                if (ImGui::IsMouseDown(button))
                    return true;
            }
            return false;
        }

        bool IsAnyMouseButtonClicked()
        {
            for (i32 button = 0; button < ImGuiMouseButton_COUNT; ++button)
            {
                if (ImGui::IsMouseClicked(button))
                    return true;
            }
            return false;
        }
    }

    GamePanel::GamePanel(EditorContext& context)
        : EditorPanel(context, Name),
          m_Canvas({ .ClearColor = DefaultCamera.ClearColor, .FixedAspect = DefaultCamera.FixedAspect,
                     .UI = true, .InputItem = true }) {}

    void GamePanel::OnUpdate(Timestep)
    {
        Scene* scene = GetContext().ActiveScene;
        if (scene == nullptr) return;

        const Entity cameraEntity = scene->GetPrimaryCamera();
        const CameraComponent& settings = cameraEntity.IsValid() ? cameraEntity.GetComponent<CameraComponent>()
                                                                 : DefaultCamera;
        const TransformComponent transform = cameraEntity.IsValid() ? cameraEntity.GetRenderTransform()
                                                                    : DefaultTransform;

        const RenderPipelineData pipeline = GetContext().GetRenderPipeline();

        m_Canvas.SetClearColor(settings.ClearColor);
        m_Canvas.SetFixedAspect(settings.UseFixedAspect ? std::optional(settings.FixedAspect) : std::nullopt);
        m_Canvas.GetMeshRenderer().SetPipeline(pipeline);

        const glm::vec2 size = m_Canvas.GetSize();
        const f32 aspect = settings.UseFixedAspect ? settings.FixedAspect : size.x / size.y;
        const SceneCamera camera = MakeSceneCamera(settings, transform, aspect);

        GetContext().GameViewSize = size;

        m_Canvas.Render(pipeline.Limit(settings.Tonemap),
            [&](MeshRenderer& meshes)
            {
                m_SceneRenderer.PrepareRendering(*scene, meshes, camera);
            },
            [&](MeshRenderer& meshes)
            {
                m_SceneRenderer.RenderMeshes(*scene, meshes, camera, settings.Background == CameraBackground::Skybox);
            },
            [&](Renderer2D& sprites, LineRenderer&)
            {
                m_SceneRenderer.RenderSprites(*scene, sprites, camera);
                GameUI::Render(*scene, m_Canvas.GetUIRenderer(), size);
            });
    }

    void GamePanel::OnImGuiRender()
    {
        if (!m_Open)
        {
            ReleaseInput();
            return;
        }

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        const bool visible = ImGui::Begin(GetName().c_str(), &m_Open);
        ImGui::PopStyleVar();

        if (ConsumeFocusRequest())
            ImGui::SetWindowFocus();

        bool hasImage = false;

        if (visible)
        {
            const ImVec2 available = ImGui::GetContentRegionAvail();
            hasImage = available.x >= 1.0f && available.y >= 1.0f;

            m_Canvas.Draw();

            if (hasImage)
            {
                UpdateCursor();
                PublishInput();
            }
        }

        ImGui::End();

        if (!hasImage)
            ReleaseInput();
    }

    void GamePanel::PublishInput()
    {
        if (!IsAnyMouseButtonDown())
            m_MouseCaptured = false;
        else if (m_Canvas.IsHovered() && IsAnyMouseButtonClicked())
            m_MouseCaptured = true;

        Input::SetViewport({
            .Size             = m_Canvas.GetSize(),
            .MousePosition    = m_Canvas.ToViewport(ImGui::GetIO().MousePos),
            .CapturesMouse    = m_Canvas.IsHovered() || m_MouseCaptured || m_CursorLocked,
            .CapturesKeyboard = m_Canvas.IsActive() || m_CursorLocked
        });
    }

    void GamePanel::ReleaseInput()
    {
        m_MouseCaptured = false;
        m_CursorLocked = false;
        Application::Get().GetWindow().SetCursorMode(CursorMode::Normal);
        Input::ClearViewport();
    }

    void GamePanel::UpdateCursor()
    {
        const CursorMode wanted = GetContext().IsPlaying() ? GameWindow::GetCursorMode() : CursorMode::Normal;

        if (wanted == CursorMode::Normal)
            m_CursorReleased = false;
        else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            m_CursorReleased = true;
        else if (m_Canvas.IsHovered() && IsAnyMouseButtonClicked())
            m_CursorReleased = false;

        const bool active = !m_CursorReleased && ImGui::IsWindowFocused() &&
                            ImGui::GetWindowViewport() == ImGui::GetMainViewport();

        m_CursorLocked = active && wanted == CursorMode::Locked;
        Application::Get().GetWindow().SetCursorMode(m_CursorLocked ? CursorMode::Locked : CursorMode::Normal);

        if (active && wanted == CursorMode::Hidden && m_Canvas.IsHovered())
            ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    }
}
