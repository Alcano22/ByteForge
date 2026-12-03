#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Assets/DirectoryWatcher.h"

namespace ByteForge
{
    class BYTEFORGE_API AssetHotReload : NonCopyable
    {
    public:
        static constexpr f32 PollInterval = 0.5f;

        AssetHotReload();

        void Update(f32 deltaSeconds);
        void Poll();

    private:
        DirectoryWatcher m_Assets;
        DirectoryWatcher m_EngineShaders;
        f32 m_SinceLastPoll = 0.0f;
    };
}
