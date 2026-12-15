#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Buffer.h"
#include "Engine/Renderer/ShaderLibrary.h"

#include <filesystem>
#include <string>
#include <vector>

namespace ByteForge
{
    struct ShaderMaterialValue
    {
        std::string Name;
        ShaderDataType Type = ShaderDataType::None;
        u32 Offset = 0;
        u32 Size = 0;
    };

    struct ShaderMaterialLayout
    {
        std::vector<ShaderMaterialValue> Values;
        std::vector<std::string> Textures;
        u32 UniformBlockCount = 0;
    };

    struct ShaderCompileOptions
    {
        std::vector<std::string> Defines;
        std::vector<fs::path> IncludeDirectories;
    };

    class BYTEFORGE_API Shader
    {
    public:
        static constexpr u32 MaterialSet = 1;

        virtual ~Shader() = default;

        [[nodiscard]] virtual const ShaderMaterialLayout& GetMaterialLayout() const = 0;

        [[nodiscard]] virtual ShaderKind GetKind() const = 0;

        static Ref<Shader> Create(const std::string& vertexSrc, const std::string& fragmentSrc);

        [[nodiscard]] static Ref<Shader> Load(const fs::path& path, std::vector<std::string> defines = {});
        [[nodiscard]] static Ref<Shader> LoadCompute(const fs::path& path, std::vector<std::string> defines = {});

        [[nodiscard]] static Ref<Shader> CreateFromSource(const fs::path& path, std::string code,
                                                          ShaderCompileOptions options = {});

        [[nodiscard]] static Ref<Shader> CreatePrecompiled(const fs::path& path, ShaderBinaries binaries);
    };
}
