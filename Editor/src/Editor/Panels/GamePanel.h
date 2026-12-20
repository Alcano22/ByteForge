#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/Viewport/ViewportCanvas.h"

#include <Engine/Scene/SceneRenderer.h>

namespace ByteForge
{
    class GamePanel : public EditorPanel
    {
    public:
        static constexpr const char* Name = "Game";

        explicit GamePanel(EditorContext& context);

        void OnUpdate(Timestep) override;
        void OnImGuiRender() override;

    private:
        void PublishInput();
        void ReleaseInput();

        void UpdateCursor();

    private:
        ViewportCanvas m_Canvas;
        SceneRenderer m_SceneRenderer;

        bool m_MouseCaptured = false;
        bool m_CursorLocked = false;
        bool m_CursorReleased = false;
    };
}
