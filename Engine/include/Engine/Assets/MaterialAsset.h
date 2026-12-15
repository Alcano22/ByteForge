#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/ShaderAsset.h"
#include "Engine/Assets/TextureAsset.h"
#include "Engine/Scene/UUID.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace ByteForge
{
    inline constexpr const char* MaterialExtension = ".bfmat";

    enum class MaterialParameterType : u8
    {
        Int,
        Float,
        Vector2,
        Vector3,
        Vector4,
        Texture
    };

    struct MaterialTexture
    {
        UUID Handle{ 0 };

        bool operator==(const MaterialTexture&) const = default;
    };

    using MaterialValue = std::variant<i32, f32, glm::vec2, glm::vec3, glm::vec4, MaterialTexture>;

    [[nodiscard]] BYTEFORGE_API MaterialParameterType GetMaterialParameterType(const MaterialValue& value);
    [[nodiscard]] BYTEFORGE_API MaterialParameterType GetMaterialParameterType(const ShaderProperty& property);

    enum class SurfaceType : u8
    {
        Opaque,
        Transparent
    };

    enum class TransparencyMode : u8
    {
        Alpha,
        Premultiplied,
        Additive,
        Multiply
    };

    struct MaterialData
    {
        UUID Shader = SpriteUnlitShaderId;
        std::map<std::string, MaterialValue, std::less<>> Parameters;
        bool DoubleSided = false;
        SurfaceType Surface = SurfaceType::Opaque;
        TransparencyMode Transparency = TransparencyMode::Alpha;
        bool TransparentShadows = false;

        bool operator==(const MaterialData&) const = default;
    };

    [[nodiscard]] BYTEFORGE_API MaterialValue ResolveMaterialValue(const MaterialData& data,
                                                                   const ShaderProperty& property);

    [[nodiscard]] BYTEFORGE_API std::vector<std::string> FindUnusedMaterialValues(
        const MaterialData& data, std::span<const ShaderProperty> properties);

    class BYTEFORGE_API MaterialAsset
    {
    public:
        using DataType = MaterialData;

        MaterialAsset(UUID handle, MaterialData data);

        [[nodiscard]] UUID GetHandle() const { return m_Handle; }
        [[nodiscard]] const MaterialData& GetData() const { return m_Data; }
        [[nodiscard]] u64 GetRevision() const { return m_Revision; }

        [[nodiscard]] const Ref<ShaderAsset>& GetShader() const { return m_Shader; }

        [[nodiscard]] const TextureAsset* FindTexture(UUID handle) const;

        void ResolveDependencies();

    private:
        void SetData(MaterialData data);

    private:
        template<typename> friend class DocumentStore;

        UUID m_Handle;
        MaterialData m_Data;
        u64 m_Revision = 0;

        Ref<ShaderAsset> m_Shader;
        std::unordered_map<UUID, Ref<TextureAsset>> m_Textures;
    };

    [[nodiscard]] BYTEFORGE_API Result<MaterialData> ParseMaterial(const nlohmann::json& data);
    [[nodiscard]] BYTEFORGE_API nlohmann::json SerializeMaterial(const MaterialData& data);
}
