#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/ShaderLibrary.h"

#include <filesystem>

namespace ByteForge
{
    struct ShaderSource;

    class BYTEFORGE_API ShaderCache
    {
    public:
        static constexpr u64 DefaultMaxBytes = 256ull * 1024 * 1024;

        static void Enable(const fs::path& directory, u64 maxBytes = DefaultMaxBytes);
        static void Disable();
        [[nodiscard]] static bool IsEnabled();

        [[nodiscard]] static ShaderBinaries GetOrCompile(const ShaderSource& source);
    };
}
