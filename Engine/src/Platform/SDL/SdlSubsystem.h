#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"

#include <SDL3/SDL_init.h>

namespace ByteForge
{
    class SdlSubsystem : NonCopyable
    {
    public:
        explicit SdlSubsystem(SDL_InitFlags flags);
        ~SdlSubsystem();

        [[nodiscard]] bool IsInitialized() const { return m_Initialized; }

    private:
        SDL_InitFlags m_Flags;
        bool m_Initialized = false;

        static u32 s_ActiveCount;
    };
}
