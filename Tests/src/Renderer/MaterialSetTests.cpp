#include "TestUtilities.h"

#include <Engine/Assets/ShaderAsset.h>
#include <Engine/Renderer/MaterialLimits.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

using namespace ByteForge;

namespace
{
    struct MaterialSetUsage
    {
        u32 Textures = 0;
        u32 Samplers = 0;
    };

    std::string ReadSource(const fs::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        REQUIRE(stream.good());
        return { std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>() };
    }

    void Count(const std::string& code, MaterialSetUsage& usage)
    {
        static const std::regex binding(R"(\[\[vk::binding\(\s*\d+\s*,\s*1\s*\)\]\]\s*(\w+))");

        for (auto it = std::sregex_iterator(code.begin(), code.end(), binding); it != std::sregex_iterator(); ++it)
        {
            const std::string type = (*it)[1];
            if (type.starts_with("Texture"))
                ++usage.Textures;
            else if (type.starts_with("Sampler"))
                ++usage.Samplers;
        }
    }

    MaterialSetUsage CountMaterialSet(const fs::path& file)
    {
        const std::string code = ReadSource(file);

        MaterialSetUsage usage;
        Count(code, usage);

        const std::array<fs::path, 1> roots{ fs::path(BYTEFORGE_SHADER_DIR) };
        for (const fs::path& include : ResolveShaderIncludes(file, code, roots))
            Count(ReadSource(include), usage);

        return usage;
    }
}

TEST_CASE("Every built-in shader fits into the material descriptor set", "[renderer][shader]")
{
    for (const BuiltInShader& shader : GetBuiltInShaders())
    {
        CAPTURE(shader.File);

        const MaterialSetUsage usage = CountMaterialSet(fs::path(BYTEFORGE_SHADER_DIR) / shader.File);
        CHECK(usage.Textures <= MaxMaterialSetTextures);
        CHECK(usage.Samplers <= MaxMaterialSetSamplers);

        if (shader.Domain == ShaderDomain::Mesh)
            CHECK(usage.Textures >= 8);
    }
}
