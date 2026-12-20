#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Input/CursorMode.h"

#include <optional>

namespace ByteForge
{
    class BYTEFORGE_API GameWindow
    {
    public:
        static void Reset();

        [[nodiscard]] static CursorMode GetCursorMode();
        static void SetCursorMode(CursorMode mode);

        [[nodiscard]] static bool IsFullscreen();
        static void SetFullscreen(bool fullscreen);
        [[nodiscard]] static std::optional<bool> TakeFullscreenRequest();
        static void PublishFullscreen(bool fullscreen);

        static void RequestQuit();
        [[nodiscard]] static bool TakeQuitRequest();
    };
}
