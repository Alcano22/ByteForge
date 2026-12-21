#include "Engine/Core/Window.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/Utf8.h"
#include "Engine/Event/ApplicationEvent.h"
#include "Engine/Event/KeyEvent.h"
#include "Engine/Event/MouseEvent.h"
#include "Engine/Renderer/GraphicsContext.h"
#include "Engine/Renderer/ImageDecoder.h"
#include "Platform/SDL/SdlSubsystem.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ByteForge
{
    namespace
    {
        struct SurfaceDestroyer
        {
            void operator()(SDL_Surface* surface) const { SDL_DestroySurface(surface); }
        };

        std::optional<KeyCode> ToKeyCode(const SDL_Scancode scancode)
        {
            const auto offset = [scancode](const SDL_Scancode first, const KeyCode base)
            {
                return static_cast<KeyCode>(static_cast<u16>(base) + static_cast<u16>(scancode - first));
            };

            if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z)
                return offset(SDL_SCANCODE_A, KeyCode::A);
            if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_9)
                return offset(SDL_SCANCODE_1, KeyCode::D1);
            if (scancode >= SDL_SCANCODE_F1 && scancode <= SDL_SCANCODE_F12)
                return offset(SDL_SCANCODE_F1, KeyCode::F1);
            if (scancode >= SDL_SCANCODE_KP_1 && scancode <= SDL_SCANCODE_KP_9)
                return offset(SDL_SCANCODE_KP_1, KeyCode::KP1);

            switch (scancode)
            {
                case SDL_SCANCODE_0:            return KeyCode::D0;
                case SDL_SCANCODE_SPACE:        return KeyCode::Space;
                case SDL_SCANCODE_APOSTROPHE:   return KeyCode::Apostrophe;
                case SDL_SCANCODE_COMMA:        return KeyCode::Comma;
                case SDL_SCANCODE_MINUS:        return KeyCode::Minus;
                case SDL_SCANCODE_PERIOD:       return KeyCode::Period;
                case SDL_SCANCODE_SLASH:        return KeyCode::Slash;
                case SDL_SCANCODE_SEMICOLON:    return KeyCode::Semicolon;
                case SDL_SCANCODE_EQUALS:       return KeyCode::Equal;
                case SDL_SCANCODE_LEFTBRACKET:  return KeyCode::LeftBracket;
                case SDL_SCANCODE_BACKSLASH:    return KeyCode::Backslash;
                case SDL_SCANCODE_RIGHTBRACKET: return KeyCode::RightBracket;
                case SDL_SCANCODE_GRAVE:        return KeyCode::GraveAccent;

                case SDL_SCANCODE_ESCAPE:       return KeyCode::Escape;
                case SDL_SCANCODE_RETURN:       return KeyCode::Enter;
                case SDL_SCANCODE_TAB:          return KeyCode::Tab;
                case SDL_SCANCODE_BACKSPACE:    return KeyCode::Backspace;
                case SDL_SCANCODE_INSERT:       return KeyCode::Insert;
                case SDL_SCANCODE_DELETE:       return KeyCode::Delete;
                case SDL_SCANCODE_RIGHT:        return KeyCode::Right;
                case SDL_SCANCODE_LEFT:         return KeyCode::Left;
                case SDL_SCANCODE_DOWN:         return KeyCode::Down;
                case SDL_SCANCODE_UP:           return KeyCode::Up;
                case SDL_SCANCODE_PAGEUP:       return KeyCode::PageUp;
                case SDL_SCANCODE_PAGEDOWN:     return KeyCode::PageDown;
                case SDL_SCANCODE_HOME:         return KeyCode::Home;
                case SDL_SCANCODE_END:          return KeyCode::End;
                case SDL_SCANCODE_CAPSLOCK:     return KeyCode::CapsLock;
                case SDL_SCANCODE_SCROLLLOCK:   return KeyCode::ScrollLock;
                case SDL_SCANCODE_NUMLOCKCLEAR: return KeyCode::NumLock;
                case SDL_SCANCODE_PRINTSCREEN:  return KeyCode::PrintScreen;
                case SDL_SCANCODE_PAUSE:        return KeyCode::Pause;

                case SDL_SCANCODE_KP_0:         return KeyCode::KP0;
                case SDL_SCANCODE_KP_PERIOD:    return KeyCode::KPDecimal;
                case SDL_SCANCODE_KP_DIVIDE:    return KeyCode::KPDivide;
                case SDL_SCANCODE_KP_MULTIPLY:  return KeyCode::KPMultiply;
                case SDL_SCANCODE_KP_MINUS:     return KeyCode::KPSubtract;
                case SDL_SCANCODE_KP_PLUS:      return KeyCode::KPAdd;
                case SDL_SCANCODE_KP_ENTER:     return KeyCode::KPEnter;
                case SDL_SCANCODE_KP_EQUALS:    return KeyCode::KPEqual;

                case SDL_SCANCODE_LSHIFT:       return KeyCode::LeftShift;
                case SDL_SCANCODE_LCTRL:        return KeyCode::LeftControl;
                case SDL_SCANCODE_LALT:         return KeyCode::LeftAlt;
                case SDL_SCANCODE_LGUI:         return KeyCode::LeftSuper;
                case SDL_SCANCODE_RSHIFT:       return KeyCode::RightShift;
                case SDL_SCANCODE_RCTRL:        return KeyCode::RightControl;
                case SDL_SCANCODE_RALT:         return KeyCode::RightAlt;
                case SDL_SCANCODE_RGUI:         return KeyCode::RightSuper;
                case SDL_SCANCODE_APPLICATION:  return KeyCode::Menu;

                default:                        return std::nullopt;
            }
        }

        std::optional<MouseButton> ToMouseButton(const u8 button)
        {
            switch (button)
            {
                case SDL_BUTTON_LEFT:   return MouseButton::ButtonLeft;
                case SDL_BUTTON_RIGHT:  return MouseButton::ButtonRight;
                case SDL_BUTTON_MIDDLE: return MouseButton::ButtonMiddle;
                case SDL_BUTTON_X1:     return MouseButton::Button3;
                case SDL_BUTTON_X2:     return MouseButton::Button4;
                default:                return std::nullopt;
            }
        }
    }

    Window::Window(const WindowProps& props)
    {
        m_Data.Title = props.Title;
        m_Data.Width = props.Width;
        m_Data.Height = props.Height;

#if defined(__linux__)
        if (props.PreferX11)
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11,wayland");
#endif

        SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");

        m_Video = MakeScope<SdlSubsystem>(SDL_INIT_VIDEO);
        if (!m_Video->IsInitialized())
            throw Error("Failed to initialize SDL video: {}", SDL_GetError());

        CORE_DEBUG("SDL runs on {}", GetWindowSystemName());

        SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
        if (!props.Visible)
            flags |= SDL_WINDOW_HIDDEN;

        SDL_Window* rawWindow = SDL_CreateWindow(props.Title.c_str(), static_cast<i32>(m_Data.Width),
                                                 static_cast<i32>(m_Data.Height), flags);
        if (!rawWindow)
            throw Error("Failed to create the window: {}", SDL_GetError());

        m_Window = WrapScope(rawWindow, SdlWindowDestroyer{});

        SetIcon(props.Icons);

        i32 framebufferWidth = 0, framebufferHeight = 0;
        SDL_GetWindowSizeInPixels(m_Window.get(), &framebufferWidth, &framebufferHeight);
        m_Data.FramebufferWidth = static_cast<u32>(framebufferWidth);
        m_Data.FramebufferHeight = static_cast<u32>(framebufferHeight);

        CORE_DEBUG("Created window '{}' ({}x{})", m_Data.Title, m_Data.Width, m_Data.Height);

        m_Context = GraphicsContext::Create(m_Window.get(), props.VSync);
        m_Context->Init();
    }

    Window::~Window() = default;

    void Window::SdlWindowDestroyer::operator()(SDL_Window* window) const { SDL_DestroyWindow(window); }

    void Window::PollEvents(const NativeEventFn& onNativeEvent)
    {
        SDL_Event nativeEvent;
        while (SDL_PollEvent(&nativeEvent))
        {
            if (onNativeEvent)
                onNativeEvent(nativeEvent);

            HandleEvent(nativeEvent);
        }
    }

    void Window::WaitEvents(const u32 timeoutMs) const
    {
        SDL_WaitEventTimeout(nullptr, static_cast<i32>(timeoutMs));
    }

    bool Window::IsMinimized() const
    {
        if (m_Data.FramebufferWidth == 0 || m_Data.FramebufferHeight == 0)
            return true;

        return (SDL_GetWindowFlags(m_Window.get()) & SDL_WINDOW_MINIMIZED) != 0;
    }

    void Window::SetTitle(const std::string& title)
    {
        if (title == m_Data.Title) return;

        m_Data.Title = title;
        SDL_SetWindowTitle(m_Window.get(), title.c_str());
    }

    void Window::SetIcon(const std::vector<fs::path>& files)
    {
        if (files.empty()) return;

        std::vector<DecodedImage> decoded;
        decoded.reserve(files.size());

        for (const fs::path& file : files)
        {
            Result<DecodedImage> image = DecodeImage(file);
            if (!image)
            {
                CORE_WARN("Cannot load the window icon '{}': {}", ToUtf8(file), image.error());
                continue;
            }
            decoded.push_back(std::move(*image));
        }

        if (decoded.empty()) return;

        std::ranges::sort(decoded, std::ranges::greater{}, &DecodedImage::Width);

        const auto toSurface = [](DecodedImage& image)
        {
            return WrapScope(SDL_CreateSurfaceFrom(static_cast<i32>(image.Width),
                                                   static_cast<i32>(image.Height),
                                                   SDL_PIXELFORMAT_RGBA32,
                                                   image.Pixels.data(),
                                                   static_cast<i32>(image.Width * 4)),
                             SurfaceDestroyer{});
        };

        const auto icon = toSurface(decoded.front());
        if (!icon)
        {
            CORE_WARN("Cannot create the window icon: {}", SDL_GetError());
            return;
        }

        for (usize i = 1; i < decoded.size(); ++i)
        {
            const auto alternate = toSurface(decoded[i]);
            if (alternate)
                SDL_AddSurfaceAlternateImage(icon.get(), alternate.get());
        }

        if (!SDL_SetWindowIcon(m_Window.get(), icon.get()))
            CORE_DEBUG("The window system does not take window icons: {}", SDL_GetError());
    }

    void Window::SetCursorMode(const CursorMode mode)
    {
        if (mode == m_CursorMode) return;
        m_CursorMode = mode;

        if (!SDL_SetWindowRelativeMouseMode(m_Window.get(), mode == CursorMode::Locked))
            CORE_WARN("Cannot change the mouse lock: {}", SDL_GetError());

        if (mode == CursorMode::Normal)
            SDL_ShowCursor();
        else
            SDL_HideCursor();
    }

    bool Window::IsFullscreen() const
    {
        return (SDL_GetWindowFlags(m_Window.get()) & SDL_WINDOW_FULLSCREEN) != 0;
    }

    void Window::SetFullscreen(const bool fullscreen)
    {
        if (!SDL_SetWindowFullscreen(m_Window.get(), fullscreen))
        {
            CORE_WARN("Cannot change the fullscreen mode: {}", SDL_GetError());
            return;
        }

        SDL_SyncWindow(m_Window.get());
    }

    const char* Window::GetWindowSystemName()
    {
        const char* driver = SDL_GetCurrentVideoDriver();
        if (!driver) return "unknown";

        const std::string_view name = driver;
        if (name == "windows") return "Windows";
        if (name == "cocoa")   return "macOS";
        if (name == "x11")     return "X11";
        if (name == "wayland") return "Wayland";
        return driver;
    }

    void Window::HandleEvent(const SDL_Event& nativeEvent)
    {
        if (nativeEvent.type != SDL_EVENT_QUIT && SDL_GetWindowFromEvent(&nativeEvent) != m_Window.get()) return;

        switch (nativeEvent.type)
        {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            {
                WindowCloseEvent event;
                m_Data.EventCallback(event);
                break;
            }

            case SDL_EVENT_WINDOW_RESIZED:
            {
                m_Data.Width = static_cast<u32>(nativeEvent.window.data1);
                m_Data.Height = static_cast<u32>(nativeEvent.window.data2);

                WindowResizedEvent event(m_Data.Width, m_Data.Height);
                m_Data.EventCallback(event);
                break;
            }

            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            {
                m_Data.FramebufferWidth = static_cast<u32>(nativeEvent.window.data1);
                m_Data.FramebufferHeight = static_cast<u32>(nativeEvent.window.data2);

                FramebufferResizedEvent event(m_Data.FramebufferWidth, m_Data.FramebufferHeight);
                m_Data.EventCallback(event);
                break;
            }

            case SDL_EVENT_DROP_BEGIN:
                m_DroppedFiles.clear();
                break;

            case SDL_EVENT_DROP_POSITION:
            {
                FileDragMovedEvent event(nativeEvent.drop.x, nativeEvent.drop.y);
                m_Data.EventCallback(event);
                break;
            }

            case SDL_EVENT_DROP_FILE:
                if (nativeEvent.drop.data != nullptr)
                    m_DroppedFiles.push_back(PathFromUtf8(nativeEvent.drop.data));
                m_DropX = nativeEvent.drop.x;
                m_DropY = nativeEvent.drop.y;
                break;

            case SDL_EVENT_DROP_COMPLETE:
            {
                if (!m_DroppedFiles.empty())
                {
                    FilesDroppedEvent event(std::exchange(m_DroppedFiles, {}), m_DropX, m_DropY);
                    m_Data.EventCallback(event);
                }

                FileDragEndedEvent event;
                m_Data.EventCallback(event);
                break;
            }

            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
            {
                const std::optional<KeyCode> key = ToKeyCode(nativeEvent.key.scancode);
                if (!key) break;

                if (nativeEvent.key.down)
                {
                    KeyPressedEvent event(*key, nativeEvent.key.repeat);
                    m_Data.EventCallback(event);
                } else
                {
                    KeyReleasedEvent event(*key);
                    m_Data.EventCallback(event);
                }
                break;
            }

            case SDL_EVENT_TEXT_INPUT:
            {
                for (const char32_t codepoint : DecodeUtf8(nativeEvent.text.text))
                {
                    KeyTypedEvent event(static_cast<u32>(codepoint));
                    m_Data.EventCallback(event);
                }
                break;
            }

            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
            {
                const std::optional<MouseButton> button = ToMouseButton(nativeEvent.button.button);
                if (!button) break;

                if (nativeEvent.button.down)
                {
                    MouseButtonPressedEvent event(*button);
                    m_Data.EventCallback(event);
                } else
                {
                    MouseButtonReleasedEvent event(*button);
                    m_Data.EventCallback(event);
                }
                break;
            }

            case SDL_EVENT_MOUSE_WHEEL:
            {
                MouseScrolledEvent event(-nativeEvent.wheel.x, nativeEvent.wheel.y);
                m_Data.EventCallback(event);
                break;
            }

            case SDL_EVENT_MOUSE_MOTION:
            {
                if (m_CursorMode == CursorMode::Locked)
                {
                    MouseMovedEvent event(nativeEvent.motion.x, nativeEvent.motion.y,
                                          nativeEvent.motion.xrel, nativeEvent.motion.yrel);
                    m_Data.EventCallback(event);
                    break;
                }

                MouseMovedEvent event(nativeEvent.motion.x, nativeEvent.motion.y);
                m_Data.EventCallback(event);
                break;
            }

            default:
                break;
        }
    }
}
