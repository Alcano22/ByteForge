#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Assets/AssetManager.h"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr i64 FormatVersion = 2;

        template<MaterialParameterType Type, typename T>
        constexpr bool Matches = std::is_same_v<std::variant_alternative_t<static_cast<usize>(Type), MaterialValue>, T>;

        static_assert(Matches<MaterialParameterType::Int,     i32>);
        static_assert(Matches<MaterialParameterType::Float,   f32>);
        static_assert(Matches<MaterialParameterType::Vector2, glm::vec2>);
        static_assert(Matches<MaterialParameterType::Vector3, glm::vec3>);
        static_assert(Matches<MaterialParameterType::Vector4, glm::vec4>);
        static_assert(Matches<MaterialParameterType::Texture, MaterialTexture>);

        std::optional<MaterialParameterType> ParseType(const std::string& name)
        {
            if (name == "Color")
                return MaterialParameterType::Vector4;

            return magic_enum::enum_cast<MaterialParameterType>(name);
        }

        template<glm::length_t N>
        Result<MaterialValue> ParseVectorValue(const std::string& name, const nlohmann::json& value)
        {
            if (!value.is_array() || value.size() != static_cast<usize>(N))
                return Unexpected("parameter '{}' must be an array of {} numbers", name, N);

            glm::vec<N, f32> vector{ 0.0f };
            for (glm::length_t i = 0; i < N; ++i)
            {
                const nlohmann::json& component = value[static_cast<usize>(i)];
                if (!component.is_number())
                    return Unexpected("parameter '{}' must be an array of {} numbers", name, N);

                vector[i] = component.get<f32>();
            }

            return MaterialValue(vector);
        }

        Result<MaterialValue> ParseValue(const std::string& name, const nlohmann::json& data)
        {
            if (!data.is_object())
                return Unexpected("parameter '{}' must be a JSON object", name);

            const auto type = data.find("type");
            if (type == data.end() || !type->is_string())
                return Unexpected("parameter '{}' has no type", name);

            const auto value = data.find("value");
            if (value == data.end())
                return Unexpected("parameter '{}' has no value", name);

            const std::string typeName = type->get<std::string>();
            const std::optional<MaterialParameterType> parsedType = ParseType(typeName);
            if (!parsedType)
                return Unexpected("parameter '{}' has the unknown type '{}'", name, typeName);

            switch (*parsedType)
            {
                case MaterialParameterType::Float:
                    if (!value->is_number())
                        return Unexpected("parameter '{}' must be a number", name);
                    return MaterialValue(value->get<f32>());

                case MaterialParameterType::Int:
                {
                    if (!value->is_number_integer())
                        return Unexpected("parameter '{}' must be a whole number", name);

                    const i64 number = value->get<i64>();
                    if (number < std::numeric_limits<i32>::min() || number > std::numeric_limits<i32>::max())
                        return Unexpected("parameter '{}' does not fit an int", name);

                    return MaterialValue(static_cast<i32>(number));
                }

                case MaterialParameterType::Vector2: return ParseVectorValue<2>(name, *value);
                case MaterialParameterType::Vector3: return ParseVectorValue<3>(name, *value);
                case MaterialParameterType::Vector4: return ParseVectorValue<4>(name, *value);

                case MaterialParameterType::Texture:
                    if (!value->is_number_unsigned())
                        return Unexpected("parameter '{}' must be an asset handle", name);
                    return MaterialValue(MaterialTexture{ UUID(value->get<u64>()) });
            }

            return Unexpected("parameter '{}' has an invalid type", name);
        }

        template<glm::length_t N>
        nlohmann::json ToJson(const glm::vec<N, f32>& vector)
        {
            nlohmann::json array = nlohmann::json::array();
            for (glm::length_t i = 0; i < N; ++i)
                array.push_back(vector[i]);
            return array;
        }

        nlohmann::json SerializeValue(const MaterialValue& value)
        {
            nlohmann::json json{
                { "type", std::string(magic_enum::enum_name(GetMaterialParameterType(value))) }
            };

            std::visit([&](const auto& stored)
            {
                using T = std::decay_t<decltype(stored)>;
                if constexpr (std::is_same_v<T, MaterialTexture>)
                    json["value"] = static_cast<u64>(stored.Handle);
                else if constexpr (std::is_same_v<T, f32> || std::is_same_v<T, i32>)
                    json["value"] = stored;
                else
                    json["value"] = ToJson(stored);
            }, value);

            return json;
        }

        Result<UUID> ParseLegacyShader(const std::string& id)
        {
            if (id == "Sprite/Unlit") return SpriteUnlitShaderId;
            if (id == "Sprite/Lit")   return SpriteLitShaderId;
            return Unexpected("unknown built-in shader '{}'", id);
        }

        std::string LegacyParameterName(const std::string_view name)
        {
            std::string result = "u_";
            for (const char c : name)
            {
                if (c != ' ')
                    result += c;
            }
            return result;
        }
    }

    MaterialParameterType GetMaterialParameterType(const MaterialValue& value)
    {
        return static_cast<MaterialParameterType>(value.index());
    }

    MaterialParameterType GetMaterialParameterType(const ShaderProperty& property)
    {
        switch (property.Type)
        {
            case ShaderPropertyType::Int:     return MaterialParameterType::Int;
            case ShaderPropertyType::Float:   return MaterialParameterType::Float;
            case ShaderPropertyType::Vector2: return MaterialParameterType::Vector2;
            case ShaderPropertyType::Vector3: return MaterialParameterType::Vector3;
            case ShaderPropertyType::Vector4:
            case ShaderPropertyType::Color:   return MaterialParameterType::Vector4;
            case ShaderPropertyType::Texture: return MaterialParameterType::Texture;
        }
        return MaterialParameterType::Float;
    }

    MaterialValue ResolveMaterialValue(const MaterialData& data, const ShaderProperty& property)
    {
        const MaterialParameterType type = GetMaterialParameterType(property);

        if (const auto it = data.Parameters.find(property.Name);
            it != data.Parameters.end() && GetMaterialParameterType(it->second) == type)
        {
            return it->second;
        }

        switch (type)
        {
            case MaterialParameterType::Float:   return property.Default.x;
            case MaterialParameterType::Vector2: return glm::vec2(property.Default);
            case MaterialParameterType::Vector3: return glm::vec3(property.Default);
            case MaterialParameterType::Vector4: return property.Default;
            case MaterialParameterType::Int:     return static_cast<i32>(property.Default.x);
            case MaterialParameterType::Texture: return MaterialTexture{};
        }
        return property.Default.x;
    }

    std::vector<std::string> FindUnusedMaterialValues(const MaterialData& data,
                                                      const std::span<const ShaderProperty> properties)
    {
        std::vector<std::string> unused;
        for (const auto& [name, value] : data.Parameters)
        {
            const auto property = std::ranges::find(properties, name, &ShaderProperty::Name);
            if (property == properties.end() || GetMaterialParameterType(*property) != GetMaterialParameterType(value))
                unused.push_back(name);
        }
        return unused;
    }

    MaterialAsset::MaterialAsset(const UUID handle, MaterialData data)
        : m_Handle(handle), m_Data(std::move(data)) {}

    const TextureAsset* MaterialAsset::FindTexture(const UUID handle) const
    {
        const auto it = m_Textures.find(handle);
        return it != m_Textures.end() ? it->second.get() : nullptr;
    }

    void MaterialAsset::SetData(MaterialData data)
    {
        m_Data = std::move(data);
        ++m_Revision;
    }

    void MaterialAsset::ResolveDependencies()
    {
        m_Shader = m_Data.Shader.IsSet() ? AssetManager::LoadShader(m_Data.Shader) : nullptr;

        m_Textures.clear();
        for (const auto& [name, value] : m_Data.Parameters)
        {
            const auto* texture = std::get_if<MaterialTexture>(&value);
            if (texture != nullptr && texture->Handle.IsSet())
                m_Textures.try_emplace(texture->Handle, AssetManager::LoadTexture2D(texture->Handle));
        }
    }

    Result<MaterialData> ParseMaterial(const nlohmann::json& data)
    {
        if (!data.is_object())
            return Unexpected("expected a JSON object");

        i64 version = FormatVersion;
        if (const auto field = data.find("version"); field != data.end())
        {
            if (!field->is_number_integer())
                return Unexpected("'version' must be a whole number");

            version = field->get<i64>();
            if (version > FormatVersion)
                return Unexpected("the file was made by a newer ByteForge version (format {})", version);
        }

        const bool legacy = version < 2;

        MaterialData material;

        if (const auto shader = data.find("shader"); shader != data.end())
        {
            if (legacy)
            {
                if (!shader->is_string())
                    return Unexpected("'shader' must be a string");

                const Result<UUID> builtIn = ParseLegacyShader(shader->get<std::string>());
                if (!builtIn)
                    return Unexpected(builtIn.error());

                material.Shader = *builtIn;
            } else
            {
                if (!shader->is_number_unsigned())
                    return Unexpected("'shader' must be an asset handle");

                material.Shader = UUID(shader->get<u64>());
            }
        }

        if (const auto parameters = data.find("parameters"); parameters != data.end())
        {
            if (!parameters->is_object())
                return Unexpected("'parameters' must be a JSON object");

            for (const auto& item : parameters->items())
            {
                Result<MaterialValue> value = ParseValue(item.key(), item.value());
                if (!value)
                    return Unexpected(value.error());

                material.Parameters.emplace(legacy ? LegacyParameterName(item.key()) : item.key(), std::move(*value));
            }
        }

        if (const auto doubleSided = data.find("doubleSided"); doubleSided != data.end())
        {
            if (!doubleSided->is_boolean())
                return Unexpected("'doubleSided' must be true or false");
            material.DoubleSided = doubleSided->get<bool>();
        }

        if (const auto surface = data.find("surface"); surface != data.end())
        {
            const std::optional<SurfaceType> parsed = surface->is_string()
                ? magic_enum::enum_cast<SurfaceType>(surface->get<std::string>()) : std::nullopt;
            if (!parsed)
                return Unexpected("'surface' must be Opaque or Transparent");
            material.Surface = *parsed;
        }

        if (const auto transparency = data.find("transparency"); transparency != data.end())
        {
            const std::optional<TransparencyMode> parsed = transparency->is_string()
                ? magic_enum::enum_cast<TransparencyMode>(transparency->get<std::string>()) : std::nullopt;
            if (!parsed)
                return Unexpected("'transparency' must be Alpha, Premultiplied, Additive or Multiply");
            material.Transparency = *parsed;
        }

        if (const auto shadows = data.find("transparentShadows"); shadows != data.end())
        {
            if (!shadows->is_boolean())
                return Unexpected("'transparentShadows' must be true or false");
            material.TransparentShadows = shadows->get<bool>();
        }

        return material;
    }

    nlohmann::json SerializeMaterial(const MaterialData& data)
    {
        nlohmann::json parameters = nlohmann::json::object();
        for (const auto& [name, value] : data.Parameters)
            parameters[name] = SerializeValue(value);

        nlohmann::json json{
            { "version",    FormatVersion                 },
            { "shader",     static_cast<u64>(data.Shader) },
            { "parameters", std::move(parameters)         }
        };

        if (data.DoubleSided)
            json["doubleSided"] = true;
        if (data.Surface != SurfaceType::Opaque)
            json["surface"] = std::string(magic_enum::enum_name(data.Surface));
        if (data.Transparency != TransparencyMode::Alpha)
            json["transparency"] = std::string(magic_enum::enum_name(data.Transparency));
        if (data.TransparentShadows)
            json["transparentShadows"] = true;

        return json;
    }
}
