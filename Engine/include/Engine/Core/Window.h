#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Input/CursorMode.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct SDL_Window;
union SDL_Event;

namespace ByteForge
{
    class GraphicsContext;
    class Event;
    class SdlSubsystem;

    struct WindowProps
    {
        std::string Title = "ByteForge Application";
        u32 Width = 1280;
        u32 Height = 720;
        bool VSync = true;

        std::vector<fs::path> Icons;

        bool PreferX11 = false;
        bool Visible = true;
    };

    class BYTEFORGE_API Window
    {
    public:
        using EventCallbackFn = std::function<void(Event&)>;
        using NativeEventFn = std::function<void(const SDL_Event&)>;

        explicit Window(const WindowProps& props);
        ~Window();

        void PollEvents(const NativeEventFn& onNativeEvent = {});
        void WaitEvents(u32 timeoutMs) const;

        [[nodiscard]] bool IsMinimized() const;

        void SetEventCallback(const EventCallbackFn& callback) { m_Data.EventCallback = callback; }

        void SetTitle(const std::string& title);

        void SetIcon(const std::vector<fs::path>& files);

        [[nodiscard]] CursorMode GetCursorMode() const { return m_CursorMode; }
        void SetCursorMode(CursorMode mode);

        [[nodiscard]] bool IsFullscreen() const;
        void SetFullscreen(bool fullscreen);

        [[nodiscard]] u32 GetWidth() const { return m_Data.Width; }
        [[nodiscard]] u32 GetHeight() const { return m_Data.Height; }
        [[nodiscard]] u32 GetFramebufferWidth() const { return m_Data.FramebufferWidth; }
        [[nodiscard]] u32 GetFramebufferHeight() const { return m_Data.FramebufferHeight; }
        [[nodiscard]] SDL_Window* GetNativeWindow() const { return m_Window.get(); }

        [[nodiscard]] static const char* GetWindowSystemName();

    private:
        void HandleEvent(const SDL_Event& nativeEvent);

    private:
        struct SdlWindowDestroyer
        {
            void operator()(SDL_Window* window) const;
        };

        struct WindowData
        {
            std::string Title;
            u32 Width = 0;
            u32 Height = 0;
            u32 FramebufferWidth = 0;
            u32 FramebufferHeight = 0;
            EventCallbackFn EventCallback = [](Event&) {};
        };

        Scope<SdlSubsystem> m_Video;
        Scope<SDL_Window, SdlWindowDestroyer> m_Window;
        Scope<GraphicsContext> m_Context;
        WindowData m_Data;
        CursorMode m_CursorMode = CursorMode::Normal;

        std::vector<fs::path> m_DroppedFiles;
        f32 m_DropX = 0.0f, m_DropY = 0.0f;
    };
}
