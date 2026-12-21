#include "Renderer/BuiltInShaders.h"

#include <Engine/Renderer/ShaderLibrary.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <string>
#include <string_view>

using namespace ByteForge;

namespace
{
    constexpr std::array<std::string_view, 4> EditorOnlyShaders{
        "Outline.hlsl",
        "SelectionMask.hlsl",
        "TexturePreview.hlsl",
        "ThumbnailCompose.hlsl"
    };

    bool IsPrecompiled(const std::string& file)
    {
        return std::ranges::contains(ShaderLibrary::GetBuiltInVariants(), file, &ShaderVariant::File);
    }
}

TEST_CASE("Every built-in shader is precompiled for exported games or marked as editor-only", "[renderer][shader]")
{
    usize checked = 0;
    for (const auto& entry : fs::directory_iterator(GetBuiltInShaderDirectory()))
    {
        if (!entry.is_regular_file() || entry.path().extension() != ".hlsl") continue;

        const std::string file = entry.path().filename().string();
        ++checked;

        INFO("Add '" << file << "' to ShaderLibrary::GetBuiltInVariants, or to EditorOnlyShaders in this test");
        CHECK((IsPrecompiled(file) || std::ranges::contains(EditorOnlyShaders, file)));
    }

    CHECK(checked > 0);
}

TEST_CASE("Precompiled shader variants are listed once", "[renderer][shader]")
{
    const auto variants = ShaderLibrary::GetBuiltInVariants();
    for (usize i = 0; i < variants.size(); ++i)
    {
        for (usize j = i + 1; j < variants.size(); ++j)
        {
            const bool same = variants[i].File == variants[j].File &&
                              ShaderLibrary::MakeVariantName(variants[i].Defines) ==
                              ShaderLibrary::MakeVariantName(variants[j].Defines);
            INFO(variants[i].File << " / " << ShaderLibrary::MakeVariantName(variants[i].Defines));
            CHECK_FALSE(same);
        }
    }
}
