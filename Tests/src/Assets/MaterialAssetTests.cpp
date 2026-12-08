#include <Engine/Assets/MaterialAsset.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <string>
#include <utility>
#include <variant>

using namespace ByteForge;
using Catch::Matchers::ContainsSubstring;

namespace
{
    std::string ParseError(const char* json)
    {
        const Result<MaterialData> result = ParseMaterial(nlohmann::json::parse(json));
        REQUIRE_FALSE(result.has_value());
        return result.error();
    }

    MaterialData Parse(const char* json)
    {
        Result<MaterialData> result = ParseMaterial(nlohmann::json::parse(json));
        if (!result)
            FAIL(result.error());
        return std::move(*result);
    }

    ShaderProperty MakeProperty(std::string name, const ShaderPropertyType type, const glm::vec4 defaultValue = {})
    {
        ShaderProperty property;
        property.Name = std::move(name);
        property.Type = type;
        property.HasAlpha = true;
        property.Default = defaultValue;
        return property;
    }
}

TEST_CASE("A new material uses the built-in unlit shader without stored values", "[assets][material]")
{
    const MaterialData data;
    CHECK(data.Shader == SpriteUnlitShaderId);
    CHECK(data.Parameters.empty());
    CHECK(FindBuiltInShader(SpriteUnlitShaderId) != nullptr);
    CHECK(FindBuiltInShader(SpriteLitShaderId) != nullptr);
}

TEST_CASE("Parameter types follow the value", "[assets][material]")
{
    CHECK(GetMaterialParameterType(MaterialValue(1.0f)) == MaterialParameterType::Float);
    CHECK(GetMaterialParameterType(MaterialValue(glm::vec4(1.0f))) == MaterialParameterType::Vector4);
    CHECK(GetMaterialParameterType(MaterialValue(MaterialTexture{ UUID(7) })) == MaterialParameterType::Texture);
    CHECK(GetMaterialParameterType(MaterialValue(glm::vec2(1.0f))) == MaterialParameterType::Vector2);
    CHECK(GetMaterialParameterType(MaterialValue(glm::vec3(1.0f))) == MaterialParameterType::Vector3);
    CHECK(GetMaterialParameterType(MaterialValue(3)) == MaterialParameterType::Int);
}

TEST_CASE("A material survives a round trip", "[assets][material]")
{
    MaterialData data;
    data.Shader = UUID(99);
    data.Parameters.emplace("u_Tint", glm::vec4(0.25f, 0.5f, 0.75f, 1.0f));
    data.Parameters.emplace("u_Strength", 2.5f);
    data.Parameters.emplace("u_Count", -4);
    data.Parameters.emplace("u_Offset", glm::vec2(1.0f, 2.0f));
    data.Parameters.emplace("u_Axis", glm::vec3(0.0f, 1.0f, 0.0f));
    data.Parameters.emplace("u_NormalMap", MaterialTexture{ UUID(1234567890123ull) });

    const Result<MaterialData> parsed = ParseMaterial(SerializeMaterial(data));
    REQUIRE(parsed.has_value());
    CHECK(*parsed == data);
}

TEST_CASE("Materials are stored in a readable format", "[assets][material]")
{
    MaterialData data;
    data.Shader = SpriteLitShaderId;
    data.Parameters.emplace("u_Tint", glm::vec4(1.0f, 0.5f, 0.0f, 1.0f));
    data.Parameters.emplace("u_NormalMap", MaterialTexture{ UUID(42) });

    const nlohmann::json json = SerializeMaterial(data);

    CHECK(json.at("version") == 2);
    CHECK(json.at("shader") == static_cast<u64>(SpriteLitShaderId));
    CHECK(json.at("parameters").at("u_Tint").at("type") == "Vector4");
    CHECK(json.at("parameters").at("u_Tint").at("value") == nlohmann::json::array({ 1.0f, 0.5f, 0.0f, 1.0f }));
    CHECK(json.at("parameters").at("u_NormalMap").at("type") == "Texture");
    CHECK(json.at("parameters").at("u_NormalMap").at("value") == 42);
}

TEST_CASE("Format 1 materials are migrated on load", "[assets][material]")
{
    const MaterialData data = Parse(R"({
        "version": 1,
        "shader": "Sprite/Lit",
        "parameters": { "Tint": { "type": "Color", "value": [1, 0.5, 0, 1] } }
    })");

    CHECK(data.Shader == SpriteLitShaderId);
    REQUIRE(data.Parameters.contains("u_Tint"));
    CHECK(std::get<glm::vec4>(data.Parameters.at("u_Tint")) == glm::vec4(1.0f, 0.5f, 0.0f, 1.0f));

    CHECK_THAT(ParseError(R"({ "version": 1, "shader": "Custom/Water" })"), ContainsSubstring("'Custom/Water'"));
}

TEST_CASE("Missing fields use their defaults", "[assets][material]")
{
    CHECK(Parse("{}") == MaterialData{});
}

TEST_CASE("Values resolve to what is stored or to the property's default", "[assets][material]")
{
    const ShaderProperty tint = MakeProperty("u_Tint", ShaderPropertyType::Color, glm::vec4(1.0f));
    const ShaderProperty count = MakeProperty("u_Count", ShaderPropertyType::Int, glm::vec4(3.0f));
    const ShaderProperty mask = MakeProperty("u_Mask", ShaderPropertyType::Texture);

    MaterialData data;
    CHECK(std::get<glm::vec4>(ResolveMaterialValue(data, tint)) == glm::vec4(1.0f));
    CHECK(std::get<i32>(ResolveMaterialValue(data, count)) == 3);
    CHECK_FALSE(std::get<MaterialTexture>(ResolveMaterialValue(data, mask)).Handle.IsSet());

    data.Parameters.insert_or_assign("u_Tint", glm::vec4(0.5f));
    CHECK(std::get<glm::vec4>(ResolveMaterialValue(data, tint)) == glm::vec4(0.5f));

    data.Parameters.insert_or_assign("u_Tint", 3.0f);
    CHECK(std::get<glm::vec4>(ResolveMaterialValue(data, tint)) == glm::vec4(1.0f));
}

TEST_CASE("Values the shader does not use are found but kept", "[assets][material]")
{
    MaterialData data;
    data.Parameters.emplace("u_Tint", glm::vec4(1.0f));
    data.Parameters.emplace("u_Glow", 2.0f);
    data.Parameters.emplace("u_Count", 1.0f);

    const std::vector<ShaderProperty> properties{
        MakeProperty("u_Tint", ShaderPropertyType::Color),
        MakeProperty("u_Count", ShaderPropertyType::Int)
    };

    CHECK(FindUnusedMaterialValues(data, properties) == std::vector<std::string>{ "u_Count", "u_Glow" });
    CHECK(data.Parameters.size() == 3);
}

TEST_CASE("A new material asset starts at revision zero without a resolved shader", "[assets][material]")
{
    const MaterialAsset asset(UUID(1), MaterialData{});
    CHECK(asset.GetHandle() == UUID(1));
    CHECK(asset.GetRevision() == 0);
    CHECK(asset.GetShader() == nullptr);
    CHECK(asset.FindTexture(UUID(5)) == nullptr);
}

TEST_CASE("Malformed materials are rejected with a reason", "[assets][material]")
{
    CHECK_THAT(ParseError("[]"), ContainsSubstring("JSON object"));
    CHECK_THAT(ParseError(R"({ "version": 3 })"), ContainsSubstring("newer ByteForge"));
    CHECK_THAT(ParseError(R"({ "version": "1" })"), ContainsSubstring("version"));
    CHECK_THAT(ParseError(R"({ "shader": "Sprite/Lit" })"), ContainsSubstring("asset handle"));
    CHECK_THAT(ParseError(R"({ "version": 1, "shader": 5 })"), ContainsSubstring("string"));
    CHECK_THAT(ParseError(R"({ "parameters": [] })"), ContainsSubstring("parameters"));
}

TEST_CASE("Malformed parameters are rejected with their name", "[assets][material]")
{
    CHECK_THAT(ParseError(R"({ "parameters": { "u_Tint": 1 } })"), ContainsSubstring("'u_Tint'"));
    CHECK_THAT(ParseError(R"({ "parameters": { "u_Tint": { "value": 1 } } })"), ContainsSubstring("no type"));
    CHECK_THAT(ParseError(R"({ "parameters": { "u_Tint": { "type": "Vector4" } } })"), ContainsSubstring("no value"));
    CHECK_THAT(ParseError(R"({ "parameters": { "u_Tint": { "type": "Gradient", "value": 1 } } })"),
               ContainsSubstring("unknown type 'Gradient'"));
    CHECK_THAT(ParseError(R"({ "parameters": { "u_Tint": { "type": "Vector4", "value": [1, 1, 1] } } })"),
               ContainsSubstring("4 numbers"));
    CHECK_THAT(ParseError(R"({ "parameters": { "u_Tint": { "type": "Color", "value": [1, 1, "1", 1] } } })"),
               ContainsSubstring("4 numbers"));
    CHECK_THAT(ParseError(R"({ "parameters": { "u_Strength": { "type": "Float", "value": "2" } } })"),
               ContainsSubstring("number"));
    CHECK_THAT(ParseError(R"({ "parameters": { "u_Count": { "type": "Int", "value": 1.5 } } })"),
               ContainsSubstring("whole number"));
    CHECK_THAT(ParseError(R"({ "parameters": { "u_Map": { "type": "Texture", "value": -1 } } })"),
               ContainsSubstring("asset handle"));
}

TEST_CASE("Double-sided survives the round trip and is optional", "[assets][material]")
{
    MaterialData data{ .Shader = MeshStandardShaderId };
    CHECK_FALSE(SerializeMaterial(data).contains("doubleSided"));

    data.DoubleSided = true;
    const Result<MaterialData> read = ParseMaterial(SerializeMaterial(data));
    REQUIRE(read.has_value());
    CHECK(read->DoubleSided);
}

TEST_CASE("A double-sided value that is not a bool is rejected", "[assets][material]")
{
    nlohmann::json json = SerializeMaterial(MaterialData{ .Shader = MeshStandardShaderId });
    json["doubleSided"] = "yes";
    CHECK_FALSE(ParseMaterial(json).has_value());
}

TEST_CASE("Transparency settings survive the round trip and are optional", "[assets][material]")
{
    MaterialData data{ .Shader = MeshStandardShaderId };
    const nlohmann::json opaque = SerializeMaterial(data);
    CHECK_FALSE(opaque.contains("surface"));
    CHECK_FALSE(opaque.contains("transparency"));
    CHECK_FALSE(opaque.contains("transparentShadows"));

    data.Surface = SurfaceType::Transparent;
    data.Transparency = TransparencyMode::Premultiplied;
    data.TransparentShadows = true;

    const Result<MaterialData> read = ParseMaterial(SerializeMaterial(data));
    REQUIRE(read.has_value());
    CHECK(read->Surface == SurfaceType::Transparent);
    CHECK(read->Transparency == TransparencyMode::Premultiplied);
    CHECK(read->TransparentShadows);
}

TEST_CASE("Unknown transparency values are rejected", "[assets][material]")
{
    nlohmann::json json = SerializeMaterial(MaterialData{ .Shader = MeshStandardShaderId });
    json["surface"] = "Glass";
    CHECK_FALSE(ParseMaterial(json).has_value());

    json.erase("surface");
    json["transparency"] = 3;
    CHECK_FALSE(ParseMaterial(json).has_value());
}
