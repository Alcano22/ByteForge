#include "Renderer/Mesh/MeshMaterialQueries.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/MaterialAsset.h"

#include <variant>

namespace ByteForge::MeshMaterialQueries
{
    namespace
    {
        constexpr f32 TransparentShadowCutoff = 0.5f;
    }

    std::optional<AlphaCutout> FindAlphaCutout(const MaterialAsset* material)
    {
        if (material == nullptr)
            return std::nullopt;

        const Ref<ShaderAsset>& shader = material->GetShader();
        if (!shader || !shader->GetProgram() || shader->GetDomain() != ShaderDomain::Mesh)
            return std::nullopt;

        AlphaCutout cutout;
        const MaterialData& data = material->GetData();

        for (const ShaderProperty& property : shader->GetProperties())
        {
            const MaterialValue value = ResolveMaterialValue(data, property);

            if (property.Name == "u_AlphaCutoff" && property.Type == ShaderPropertyType::Float)
                cutout.Cutoff = std::get<f32>(value);
            else if (property.Name == "u_BaseColor" && property.Type == ShaderPropertyType::Color)
                cutout.Alpha = std::get<glm::vec4>(value).a;
            else if (property.Name == "u_UVScale" && property.Type == ShaderPropertyType::Vector2)
            {
                const glm::vec2 scale = std::get<glm::vec2>(value);
                cutout.UVTransform.x = scale.x;
                cutout.UVTransform.y = scale.y;
            } else if (property.Name == "u_UVOffset" && property.Type == ShaderPropertyType::Vector2)
            {
                const glm::vec2 offset = std::get<glm::vec2>(value);
                cutout.UVTransform.z = offset.x;
                cutout.UVTransform.w = offset.y;
            } else if (property.Name == "u_BaseColorMap" && property.Type == ShaderPropertyType::Texture)
            {
                const UUID handle = std::get<MaterialTexture>(value).Handle;
                if (const TextureAsset* texture = handle.IsSet() ? material->FindTexture(handle) : nullptr)
                    cutout.Texture = texture->GetTexture();
            }
        }

        if (data.Surface == SurfaceType::Transparent)
            cutout.Cutoff = TransparentShadowCutoff;

        if (!(cutout.Cutoff > 0.0f))
            return std::nullopt;
        return cutout;
    }

    bool IsTransparentSurface(const MaterialAsset& material)
    {
        if (material.GetData().Surface != SurfaceType::Transparent)
            return false;

        const Ref<ShaderAsset>& shader = material.GetShader();
        return shader && shader->GetProgram() && shader->GetDomain() == ShaderDomain::Mesh;
    }

    bool UsesTransmission(const MaterialAsset& material)
    {
        const Ref<ShaderAsset>& shader = material.GetShader();
        if (!shader) return false;

        for (const ShaderProperty& property : shader->GetProperties())
        {
            if (property.Name == "u_Transmission" && property.Type == ShaderPropertyType::Float)
                return std::get<f32>(ResolveMaterialValue(material.GetData(), property)) > 0.0f;
        }
        return false;
    }
}
