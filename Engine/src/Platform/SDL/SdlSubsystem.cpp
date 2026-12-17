#include "Platform/SDL/SdlSubsystem.h"

#include <SDL3/SDL.h>

namespace ByteForge
{
    u32 SdlSubsystem::s_ActiveCount = 0;

    SdlSubsystem::SdlSubsystem(const SDL_InitFlags flags)
        : m_Flags(flags)
    {
        SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");

        if (!SDL_InitSubSystem(m_Flags)) return;

        m_Initialized = true;
        ++s_ActiveCount;
    }

    SdlSubsystem::~SdlSubsystem()
    {
        if (!m_Initialized) return;

        SDL_QuitSubSystem(m_Flags);

        if (--s_ActiveCount == 0)
            SDL_Quit();
    }
}
