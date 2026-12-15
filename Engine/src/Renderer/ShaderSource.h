#pragma once

#include "Engine/Renderer/ShaderLibrary.h"

#include <filesystem>
#include <string>
#include <vector>

namespace ByteForge
{
    struct ShaderSource
    {
        fs::path Path;
        std::string Code;
        std::vector<std::string> Defines;
        std::vector<fs::path> IncludeDirectories;
        ShaderBinaries Precompiled;
        ShaderKind Kind = ShaderKind::Graphics;
    };
}
