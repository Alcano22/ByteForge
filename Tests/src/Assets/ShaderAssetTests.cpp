#include "TestUtilities.h"

#include <Engine/Assets/ShaderAsset.h>
#include <Engine/Assets/Pak.h>
#include <Engine/Renderer/ShaderLibrary.h>

#include <catch2/catch_test_macros.hpp>

#include <array>

using namespace ByteForge;
using namespace ByteForge::Tests;

namespace
{
    ShaderSourceInfo Parse(const std::string_view code)
    {
        const Result<ShaderSourceInfo> info = ParseShaderSource(code);
        RequireSuccess(info);
        return *info;
    }

    std::string ParseError(const std::string_view code)
    {
        const Result<ShaderSourceInfo> info = ParseShaderSource(code);
        REQUIRE_FALSE(info);
        return info.error();
    }

    class FakeShader final : public Shader
    {
    public:
        [[nodiscard]] const ShaderMaterialLayout& GetMaterialLayout() const override { return m_Layout; }
        [[nodiscard]] ShaderKind GetKind() const override { return ShaderKind::Graphics; }

    private:
        ShaderMaterialLayout m_Layout;
    };
}

TEST_CASE("Shader annotations attach to the declaration above or beside them", "[assets][shader]")
{
    const ShaderSourceInfo info = Parse(R"(// @domain sprite
[[vk::binding(2, 1)]] cbuffer MaterialUBO
{
    // @color
    // @tooltip Main tint
    float4 u_Tint;
    float u_Glow; // @range(0, 2.5) @name Glow Strength
    float3 _Padding;
};
// @tooltip Mask texture
[[vk::binding(3, 1)]] Texture2D<float4> u_Mask;
)");

    CHECK(info.Domain == ShaderDomain::Sprite);
    REQUIRE(info.Annotations.size() == 3);

    const ShaderAnnotations& tint = info.Annotations.at("u_Tint");
    CHECK(tint.Color);
    CHECK(tint.Tooltip == "Main tint");

    const ShaderAnnotations& glow = info.Annotations.at("u_Glow");
    REQUIRE(glow.Range);
    CHECK(glow.Range->x == 0.0f);
    CHECK(glow.Range->y == 2.5f);
    CHECK(glow.DisplayName == "Glow Strength");

    CHECK(info.Annotations.at("u_Mask").Tooltip == "Mask texture");
}

TEST_CASE("A shader without @domain is an include file", "[assets][shader]")
{
    const ShaderSourceInfo info = Parse("// Helpers\nfloat Square(float x) { return x * x; }\n");
    CHECK(info.Domain == ShaderDomain::None);
    CHECK(info.Annotations.empty());
}

TEST_CASE("Broken shader annotations name their line", "[assets][shader]")
{
    CHECK(ParseError("// @domain Sprite\n// @colour\nfloat4 u_Tint;") == "line 2: unknown annotation '@colour'");
    CHECK(ParseError("// @domain Particles") == "line 1: unknown domain 'Particles', use Sprite or Mesh");
    CHECK(ParseError("// @domain Sprite\n// @domain Mesh") == "line 2: the file already has a @domain");
    CHECK(ParseError("// @range(1, 0)\nfloat x;") == "line 1: @range needs min below max");
    CHECK(ParseError("// @range(0)\nfloat x;") == "line 1: write @range(min, max) with two numbers");
    CHECK(ParseError("// @color\n\nfloat4 u_Tint;") == "line 1: annotation is not followed by a declaration");
    CHECK(ParseError("// @color\n{") == "line 1: annotations must stand directly above or behind a declaration");
}

TEST_CASE("Include lines are scanned without running the preprocessor", "[assets][shader]")
{
    const std::vector<std::string> includes = ScanShaderIncludes(
        "#include \"ByteForge/Scene.hlsl\"\n  #  include <Common.hlsl>\n// #include \"Skipped.hlsl\"\n#define X\n");

    REQUIRE(includes.size() == 2);
    CHECK(includes[0] == "ByteForge/Scene.hlsl");
    CHECK(includes[1] == "Common.hlsl");
}

TEST_CASE("Shader includes resolve relatively, through include roots and through cycles", "[assets][shader]")
{
    const TemporaryDirectory directory;
    WriteTextFile(directory / "assets/Shaders/Common.hlsl", "#include \"Noise.hlsl\"\n#include \"Missing.hlsl\"\n");
    WriteTextFile(directory / "assets/Shaders/Noise.hlsl", "#include \"Common.hlsl\"\n");
    WriteTextFile(directory / "engine/ByteForge/Scene.hlsl", "");

    const std::vector<fs::path> roots{ directory / "engine" };
    const std::vector<fs::path> includes = ResolveShaderIncludes(
        directory / "assets/Shaders/Glow.hlsl", "#include \"Common.hlsl\"\n#include \"ByteForge/Scene.hlsl\"\n", roots);

    REQUIRE(includes.size() == 3);
    CHECK(includes[0].filename() == "Common.hlsl");
    CHECK(includes[1].filename() == "Noise.hlsl");
    CHECK(includes[2].filename() == "Scene.hlsl");
}

TEST_CASE("Material properties come from reflection, shaped by annotations", "[assets][shader]")
{
    const ShaderMaterialLayout layout{
        .Values = {
            { "u_Tint",    ShaderDataType::Float4, 0,  16 },
            { "u_Glow",    ShaderDataType::Float,  16, 4  },
            { "_Padding",  ShaderDataType::Float3, 20, 12 }
        },
        .Textures = { "u_Texture", "u_Mask" },
        .UniformBlockCount = 1
    };

    ShaderSourceInfo info{ .Domain = ShaderDomain::Sprite };
    info.Annotations["u_Tint"] = { .Color = true, .Tooltip = "Tint" };
    info.Annotations["u_Glow"] = { .Range = glm::vec2(0.0f, 2.0f) };

    const Result<std::vector<ShaderProperty>> properties = BuildShaderProperties(layout, info);
    RequireSuccess(properties);
    REQUIRE(properties->size() == 3);

    CHECK((*properties)[0].DisplayName == "Tint");
    CHECK((*properties)[0].Type == ShaderPropertyType::Color);
    CHECK((*properties)[0].HasAlpha);
    CHECK((*properties)[0].Tooltip == "Tint");

    CHECK((*properties)[1].Type == ShaderPropertyType::Float);
    CHECK((*properties)[1].Offset == 16);
    CHECK((*properties)[1].Range == glm::vec2(0.0f, 2.0f));

    CHECK((*properties)[2].Name == "u_Mask");
    CHECK((*properties)[2].Type == ShaderPropertyType::Texture);
}

TEST_CASE("Annotations that do not fit the reflected type are rejected", "[assets][shader]")
{
    ShaderSourceInfo info{ .Domain = ShaderDomain::Sprite };
    info.Annotations["u_Glow"] = { .Color = true };

    const ShaderMaterialLayout floatLayout{ .Values = { { "u_Glow", ShaderDataType::Float, 0, 4 } },
                                            .UniformBlockCount = 1 };
    const auto colorOnFloat = BuildShaderProperties(floatLayout, info);
    REQUIRE_FALSE(colorOnFloat);
    CHECK(colorOnFloat.error() == "'u_Glow': @color needs a float3 or float4");

    const ShaderMaterialLayout twoBlocks{ .UniformBlockCount = 2 };
    CHECK_FALSE(BuildShaderProperties(twoBlocks, {}));

    const ShaderMaterialLayout matrixLayout{ .Values = { { "u_Matrix", ShaderDataType::Mat4, 0, 64 } },
                                             .UniformBlockCount = 1 };
    CHECK_FALSE(BuildShaderProperties(matrixLayout, {}));
}

TEST_CASE("Shader display names drop the u_ prefix", "[assets][shader]")
{
    CHECK(MakeShaderDisplayName("u_BaseColor") == "Base Color");
    CHECK(MakeShaderDisplayName("u_UVScale") == "UV Scale");
    CHECK(MakeShaderDisplayName("glowStrength") == "Glow Strength");
}

TEST_CASE("A failed compile keeps the last working shader data", "[assets][shader]")
{
    ShaderAsset asset(UUID(5));

    ShaderProperty tint;
    tint.Name = "u_Tint";
    asset.ApplyCompileResult({ .State = ShaderAssetState::Compiled, .Domain = ShaderDomain::Sprite,
                               .Properties = { tint } });

    asset.ApplyCompileResult({ .Error = "syntax error", .Includes = { "Common.hlsl" } });

    CHECK(asset.GetState() == ShaderAssetState::Failed);
    CHECK(asset.GetError() == "syntax error");
    CHECK(asset.GetDomain() == ShaderDomain::Sprite);
    REQUIRE(asset.GetProperties().size() == 1);
    CHECK(asset.GetIncludes().size() == 1);
    CHECK(asset.GetRevision() == 2);
}

TEST_CASE("Shader variant names are sorted and stable", "[assets][shader]")
{
    CHECK(ShaderLibrary::MakeVariantName({}) == "default");

    const std::vector<std::string> defines{ "LIT", "ENTITY_ID" };
    CHECK(ShaderLibrary::MakeVariantName(defines) == "ENTITY_ID+LIT");
}

TEST_CASE("Precompiled shader asset stages live under .shaders", "[assets][shader]")
{
    CHECK(GetShaderAssetEntry(UUID(0xab), {}, ShaderStage::Vertex) == ".shaders/00000000000000ab/default.vs.spv");
    CHECK(GetShaderAssetEntry(UUID(0xab), {}, ShaderStage::Fragment) == ".shaders/00000000000000ab/default.ps.spv");

    CHECK(GetPlayerShaderVariants(ShaderDomain::Sprite).size() == 1);
    CHECK(GetPlayerShaderVariants(ShaderDomain::None).empty());
}

TEST_CASE("SPIR-V from an archive is checked before use", "[assets][shader]")
{
    const std::vector<u32> valid{ 0x07230203, 0x00010600 };
    CHECK(ShaderLibrary::ParseSpirv(std::as_bytes(std::span(valid)), "valid.spv"));

    const std::vector<u32> wrongMagic{ 0xdeadbeef };
    const auto rejected = ShaderLibrary::ParseSpirv(std::as_bytes(std::span(wrongMagic)), "broken.spv");
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error() == "'broken.spv' is not valid SPIR-V (wrong magic number)");

    const std::array<std::byte, 3> truncated{};
    CHECK_FALSE(ShaderLibrary::ParseSpirv(truncated, "short.spv"));
}

TEST_CASE("Exporting include files adds nothing, broken annotations fail", "[assets][shader]")
{
    const TemporaryDirectory directory;
    WriteTextFile(directory / "Common.hlsl", "float Square(float x) { return x * x; }\n");
    WriteTextFile(directory / "Broken.hlsl", "// @domain Sprite\n// @colour\nfloat4 u_Tint;\n");

    Result<Scope<PakWriter>> writer = PakWriter::Create(directory / "test.bfpak");
    RequireSuccess(writer);

    const Result<usize> include = PrecompileShaderAsset(**writer, UUID(1), directory / "Common.hlsl");
    RequireSuccess(include);
    CHECK(*include == 0);

    const Result<usize> broken = PrecompileShaderAsset(**writer, UUID(2), directory / "Broken.hlsl");
    REQUIRE_FALSE(broken);
    CHECK(broken.error() == "line 2: unknown annotation '@colour'");

    RequireSuccess((*writer)->Finish());
}

TEST_CASE("Each domain has its own blend default and meshes stay opaque", "[assets][shader]")
{
    CHECK(GetDefaultBlend(ShaderDomain::Sprite) == BlendMode::Alpha);
    CHECK(GetDefaultBlend(ShaderDomain::Mesh) == BlendMode::None);

    const ShaderCompileResult additive = CompileShaderAsset("Glow.hlsl", "// @domain Mesh\n// @blend Additive\n");
    CHECK(additive.State == ShaderAssetState::Failed);
    CHECK(additive.Error == "Mesh shaders are opaque for now, remove @blend or write @blend Opaque");
}

TEST_CASE("The built-in shaders cover both domains", "[assets][shader]")
{
    REQUIRE(GetBuiltInShaders().size() == 4);

    const BuiltInShader* standard = FindBuiltInShader(MeshStandardShaderId);
    REQUIRE(standard != nullptr);
    CHECK(standard->Domain == ShaderDomain::Mesh);
    CHECK(standard->File == "MeshStandard.hlsl");

    CHECK(FindBuiltInShader(SpriteLitShaderId)->Domain == ShaderDomain::Sprite);
    CHECK(FindBuiltInShader(UUID(12345)) == nullptr);
}

TEST_CASE("Shader templates pass their own annotation rules", "[assets][shader]")
{
    const ShaderSourceInfo sprite = Parse(GetShaderTemplate(ShaderDomain::Sprite));
    CHECK(sprite.Domain == ShaderDomain::Sprite);
    CHECK(sprite.Annotations.at("u_Tint").Color);
    CHECK(sprite.Annotations.at("u_Tint").Default.size() == 4);

    const ShaderSourceInfo include = Parse(GetShaderTemplate(ShaderDomain::None));
    CHECK(include.Domain == ShaderDomain::None);

    const ShaderSourceInfo mesh = Parse(GetShaderTemplate(ShaderDomain::Mesh));
    CHECK(mesh.Domain == ShaderDomain::Mesh);
    CHECK(mesh.Annotations.at("u_Roughness").Range);
}

TEST_CASE("@blend and @default are read from the source", "[assets][shader]")
{
    const ShaderSourceInfo info = Parse("// @domain Sprite\n// @blend additive\n// @color @default(1, 0.5, 0)\nfloat3 u_Glow;\n");
    CHECK(info.Blend == BlendMode::Additive);
    CHECK(info.Annotations.at("u_Glow").Default == std::vector<f32>{ 1.0f, 0.5f, 0.0f });

    CHECK(Parse("// @blend Opaque").Blend == BlendMode::None);
    CHECK_FALSE(Parse("// @domain Sprite").Blend);

    CHECK(ParseError("// @blend Glowy") == "line 1: unknown blend mode 'Glowy', use Opaque, Alpha, Additive or Multiply");
    CHECK(ParseError("// @blend Alpha\n// @blend Additive") == "line 2: the file already has a @blend");
    CHECK(ParseError("// @default()\nfloat x;") == "line 1: @default takes 1 to 4 numbers");
    CHECK(ParseError("// @default(1, 2, 3, 4, 5)\nfloat4 x;") == "line 1: @default takes 1 to 4 numbers");
}

TEST_CASE("Property defaults come from @default or the type", "[assets][shader]")
{
    const ShaderMaterialLayout layout{
        .Values = {
            { "u_Tint",   ShaderDataType::Float4, 0,  16 },
            { "u_Glow",   ShaderDataType::Float,  16, 4  },
            { "u_Count",  ShaderDataType::Int,    20, 4  },
            { "u_Offset", ShaderDataType::Float2, 24, 8  }
        },
        .UniformBlockCount = 1
    };

    ShaderSourceInfo info{ .Domain = ShaderDomain::Sprite };
    info.Annotations["u_Tint"] = { .Color = true };
    info.Annotations["u_Glow"] = { .Range = glm::vec2(0.5f, 2.0f) };
    info.Annotations["u_Count"] = { .Default = { 3.0f } };
    info.Annotations["u_Offset"] = { .Default = { 1.0f, 2.0f } };

    const Result<std::vector<ShaderProperty>> properties = BuildShaderProperties(layout, info);
    RequireSuccess(properties);
    REQUIRE(properties->size() == 4);

    CHECK((*properties)[0].Default == glm::vec4(1.0f));
    CHECK((*properties)[1].Default.x == 0.5f);
    CHECK((*properties)[2].Default.x == 3.0f);
    CHECK((*properties)[3].Default == glm::vec4(1.0f, 2.0f, 0.0f, 0.0f));

    info.Annotations["u_Offset"] = { .Default = { 1.0f } };
    const auto wrongCount = BuildShaderProperties(layout, info);
    REQUIRE_FALSE(wrongCount);
    CHECK(wrongCount.error() == "'u_Offset': @default needs 2 number(s) for a Vector2");

    info.Annotations["u_Offset"] = {};
    info.Annotations["u_Count"] = { .Default = { 1.5f } };
    const auto fractional = BuildShaderProperties(layout, info);
    REQUIRE_FALSE(fractional);
    CHECK(fractional.error() == "'u_Count': an int @default must be a whole number");
}

TEST_CASE("Shader variants are built once and cached, failures too", "[assets][shader]")
{
    ShaderAsset asset(UUID(9));

    usize calls = 0;
    bool fail = false;
    asset.ApplyCompileResult({
        .State    = ShaderAssetState::Compiled,
        .Domain   = ShaderDomain::Sprite,
        .Program  = MakeRef<FakeShader>(),
        .Variants = [&](std::span<const std::string>) -> Result<Ref<Shader>>
        {
            ++calls;
            if (fail)
                return Unexpected("variant broken");
            return Ref<Shader>(MakeRef<FakeShader>());
        }
    });

    const std::vector<std::string> entityId{ "ENTITY_ID" };
    const Result<Ref<Shader>> first = asset.GetVariant(entityId);
    const Result<Ref<Shader>> second = asset.GetVariant(entityId);
    RequireSuccess(first);
    CHECK(*first == *second);
    CHECK(*first != asset.GetProgram());
    CHECK(calls == 1);

    const Result<Ref<Shader>> defaults = asset.GetVariant({});
    RequireSuccess(defaults);
    CHECK(*defaults == asset.GetProgram());

    fail = true;
    const std::vector<std::string> lit{ "LIT" };
    CHECK_FALSE(asset.GetVariant(lit));
    CHECK_FALSE(asset.GetVariant(lit));
    CHECK(calls == 2);
}

TEST_CASE("@toggle makes an int a checkbox and @normal marks normal map textures", "[assets][shader]")
{
    const ShaderSourceInfo info = Parse("// @domain Mesh\n// @toggle\nint u_FlipGreen;\n// @normal\nTexture2D u_NormalMap;\n");
    CHECK(info.Annotations.at("u_FlipGreen").Toggle);
    CHECK(info.Annotations.at("u_NormalMap").NormalMap);

    const ShaderMaterialLayout layout{
        .Values   = { { "u_FlipGreen", ShaderDataType::Int, 0, 4 } },
        .Textures = { "u_NormalMap" },
        .UniformBlockCount = 1
    };

    const Result<std::vector<ShaderProperty>> properties = BuildShaderProperties(layout, info);
    RequireSuccess(properties);
    REQUIRE(properties->size() == 2);
    CHECK((*properties)[0].IsToggle);
    CHECK((*properties)[1].IsNormalMap);

    ShaderSourceInfo wrong{ .Domain = ShaderDomain::Mesh };
    wrong.Annotations["u_FlipGreen"] = { .NormalMap = true };
    const auto normalOnValue = BuildShaderProperties(layout, wrong);
    REQUIRE_FALSE(normalOnValue);
    CHECK(normalOnValue.error() == "'u_FlipGreen': @normal is for textures");

    const ShaderMaterialLayout floatLayout{ .Values = { { "u_Glow", ShaderDataType::Float, 0, 4 } },
                                            .UniformBlockCount = 1 };
    ShaderSourceInfo toggleOnFloat{ .Domain = ShaderDomain::Mesh };
    toggleOnFloat.Annotations["u_Glow"] = { .Toggle = true };
    const auto toggled = BuildShaderProperties(floatLayout, toggleOnFloat);
    REQUIRE_FALSE(toggled);
    CHECK(toggled.error() == "'u_Glow': @toggle needs an int");
}

TEST_CASE("@name and @tooltip end at the next annotation", "[assets][shader]")
{
    const ShaderSourceInfo info = Parse(
        "// @toggle @name Scale With Object @tooltip Tiling per meter, e.g. 2 means twice per meter\n"
        "int u_ScaleWithObject;\n"
        "// @tooltip Contact: art@studio for questions @range(0, 1)\n"
        "float u_Glow;\n");

    const ShaderAnnotations& scale = info.Annotations.at("u_ScaleWithObject");
    CHECK(scale.Toggle);
    CHECK(scale.DisplayName == "Scale With Object");
    CHECK(scale.Tooltip == "Tiling per meter, e.g. 2 means twice per meter");

    const ShaderAnnotations& glow = info.Annotations.at("u_Glow");
    CHECK(glow.Tooltip == "Contact: art@studio for questions");
    CHECK(glow.Range == glm::vec2(0.0f, 1.0f));

    CHECK(ParseError("// @name @tooltip Text\nfloat x;") == "line 1: @name needs a text");
}

TEST_CASE("@uvtransform ties a float4 to one of the shader's textures", "[assets][shader]")
{
    const ShaderSourceInfo info = Parse("// @domain Mesh\n// @uvtransform(u_Mask)\nfloat4 u_MaskTransform;\n");
    CHECK(info.Annotations.at("u_MaskTransform").UVTransformOf == "u_Mask");

    const ShaderMaterialLayout layout{
        .Values   = { { "u_MaskTransform", ShaderDataType::Float4, 0, 16 } },
        .Textures = { "u_Mask" },
        .UniformBlockCount = 1
    };

    const Result<std::vector<ShaderProperty>> properties = BuildShaderProperties(layout, info);
    RequireSuccess(properties);
    REQUIRE(properties->size() == 2);
    CHECK((*properties)[0].TransformsTexture == "u_Mask");
    CHECK((*properties)[0].Default == glm::vec4(1.0f, 1.0f, 0.0f, 0.0f));

    CHECK(ParseError("// @uvtransform\nfloat4 x;") == "line 1: write @uvtransform(texture)");

    ShaderSourceInfo unknownTexture{ .Domain = ShaderDomain::Mesh };
    unknownTexture.Annotations["u_MaskTransform"] = { .UVTransformOf = "u_Other" };
    const auto unknown = BuildShaderProperties(layout, unknownTexture);
    REQUIRE_FALSE(unknown);
    CHECK(unknown.error() == "'u_MaskTransform': @uvtransform names 'u_Other', which is no texture of this shader");

    const ShaderMaterialLayout float2Layout{
        .Values   = { { "u_MaskTransform", ShaderDataType::Float2, 0, 8 } },
        .Textures = { "u_Mask" },
        .UniformBlockCount = 1
    };
    const auto wrongType = BuildShaderProperties(float2Layout, info);
    REQUIRE_FALSE(wrongType);
    CHECK(wrongType.error() == "'u_MaskTransform': @uvtransform needs a float4, tiling in xy and offset in zw");
}
