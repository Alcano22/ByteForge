#include "Scripting/API/WindowAPI.h"
#include "Engine/Scripting/API/ScriptAPI.h"
#include "Engine/Core/GameWindow.h"

namespace ByteForge
{
    namespace Detail
    {
        inline constexpr auto CursorModeValues = ReflectScriptEnumValues<CursorMode>();
    }

    template<>
    struct ScriptEnumOf<CursorMode>
    {
        static constexpr ScriptEnum Value{ "Cursor Mode", Detail::CursorModeValues };
    };

    namespace
    {
        CursorMode CursorGetMode(const ScriptCallContext&) { return GameWindow::GetCursorMode(); }
        void CursorSetMode(const ScriptCallContext&, const CursorMode mode) { GameWindow::SetCursorMode(mode); }

        bool WindowIsFullscreen(const ScriptCallContext&) { return GameWindow::IsFullscreen(); }
        void WindowSetFullscreen(const ScriptCallContext&, const bool fullscreen)
        {
            GameWindow::SetFullscreen(fullscreen);
        }

        void ApplicationQuit(const ScriptCallContext&) { GameWindow::RequestQuit(); }
    }

    void RegisterWindowAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&CursorGetMode>("Cursor.GetMode", "Get Cursor Mode", Pure);
        api.Register<&CursorSetMode>("Cursor.SetMode", "Set Cursor Mode", Impure, { "Mode" });
        api.Register<&WindowIsFullscreen>("Window.IsFullscreen", "Is Fullscreen", Pure);
        api.Register<&WindowSetFullscreen>("Window.SetFullscreen", "Set Fullscreen", Impure, { "Fullscreen" });
        api.Register<&ApplicationQuit>("Application.Quit", "Quit Game", Impure);
    }
}
