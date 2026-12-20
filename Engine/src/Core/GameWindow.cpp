#include "Engine/Core/GameWindow.h"

#include <utility>

namespace ByteForge
{
    namespace
    {
        struct State
        {
            CursorMode Cursor = CursorMode::Normal;
            bool Fullscreen = false;
            std::optional<bool> FullscreenRequest;
            bool QuitRequested = false;
        };

        State s_State;
    }

    void GameWindow::Reset() { s_State = State{}; }

    CursorMode GameWindow::GetCursorMode() { return s_State.Cursor; }
    void GameWindow::SetCursorMode(const CursorMode mode) { s_State.Cursor = mode; }

    bool GameWindow::IsFullscreen() { return s_State.Fullscreen; }

    void GameWindow::SetFullscreen(const bool fullscreen)
    {
        s_State.Fullscreen = fullscreen;
        s_State.FullscreenRequest = fullscreen;
    }

    std::optional<bool> GameWindow::TakeFullscreenRequest()
    {
        return std::exchange(s_State.FullscreenRequest, std::nullopt);
    }

    void GameWindow::PublishFullscreen(const bool fullscreen) { s_State.Fullscreen = fullscreen; }

    void GameWindow::RequestQuit() { s_State.QuitRequested = true; }
    bool GameWindow::TakeQuitRequest() { return std::exchange(s_State.QuitRequested, false); }
}
