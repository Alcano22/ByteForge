#include "Renderer/MaterialShaderCache.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Core/Log.h"
#include "Renderer/ColorSpace.h"

#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <format>
#include <utility>
#include <vector>

namespace ByteForge
{
    namespace
    {
        bool HasValue(const Shader& program, const std::string_view name)
        {
            return std::ranges::contains(program.GetMaterialLayout().Values, name, &ShaderMaterialValue::Name);
        }

        const std::vector<std::string>& EntityIdDefines()
        {
            static const std::vector<std::string> defines{ "ENTITY_ID" };
            return defines;
        }

        BlendMode SurfaceBlend(const MaterialData& data)
        {
            if (data.Surface == SurfaceType::Opaque)
                return BlendMode::None;

            switch (data.Transparency)
            {
                case TransparencyMode::Alpha:
                case TransparencyMode::Premultiplied: return BlendMode::Premultiplied;
                case TransparencyMode::Additive:      return BlendMode::Additive;
                case TransparencyMode::Multiply:      return BlendMode::Multiply;
            }
            return BlendMode::Premultiplied;
        }
    }

    MaterialShaderCache::MaterialShaderCache(const std::string_view rendererName, const ShaderDomain domain,
                                             const bool entityIds, const bool linearizeColors,
                                             PipelineFactory createPipeline, const fs::path& errorShader,
                                             Ref<Texture2D> whiteTexture)
        : m_RendererName(rendererName), m_Domain(domain), m_EntityIds(entityIds), m_LinearizeColors(linearizeColors),
          m_CreatePipeline(std::move(createPipeline)), m_WhiteTexture(std::move(whiteTexture))
    {
        m_ErrorShader = Shader::Load(errorShader, entityIds ? EntityIdDefines() : std::vector<std::string>{});
        m_ErrorPipeline = m_CreatePipeline(m_ErrorShader, GetDefaultBlend(domain), false);

        constexpr std::array<std::byte, 4> flat{ std::byte{ 128 }, std::byte{ 128 },
                                                 std::byte{ 255 }, std::byte{ 255 } };
        m_FlatNormalTexture = Texture2D::Create(1, 1, flat, {
            .Format       = ImageFormat::RGBA8_UNORM,
            .Filter       = TextureFilter::Nearest,
            .GenerateMips = false
        });
    }

    bool MaterialShaderCache::HasTexture(const Shader& program, const std::string_view name)
    {
        return std::ranges::contains(program.GetMaterialLayout().Textures, name);
    }

    MaterialShaderCache::Resolved MaterialShaderCache::Resolve(const MaterialAsset& asset)
    {
        const Resolved error{ .Program = m_ErrorShader, .Pipeline = m_ErrorPipeline, .IsError = true };

        const Ref<ShaderAsset>& shader = asset.GetShader();
        if (!shader)
        {
            Report(asset, "it has no shader");
            return error;
        }

        if (!shader->GetProgram())
        {
            Report(asset, std::format("its shader cannot be used: {}", shader->GetError()));
            return error;
        }

        if (shader->GetDomain() != m_Domain)
        {
            Report(asset, std::format("its shader is a {} shader, but {} draws {} shaders",
                                      magic_enum::enum_name(shader->GetDomain()), m_RendererName,
                                      magic_enum::enum_name(m_Domain)));
            return error;
        }

        const Result<Ref<Shader>> program = m_EntityIds ? shader->GetVariant(EntityIdDefines()) : shader->GetVariant({});
        if (!program)
        {
            Report(asset, program.error());
            return error;
        }

        const bool mesh = m_Domain == ShaderDomain::Mesh;
        const PipelineKey key{
            .Program     = program->get(),
            .Blend       = mesh ? SurfaceBlend(asset.GetData()) : shader->GetBlend(),
            .DoubleSided = mesh && asset.GetData().DoubleSided
        };

        if (const auto it = m_Pipelines.find(key); it != m_Pipelines.end() && it->second.Program.lock() == *program)
        {
            if (!it->second.Pipeline)
                return error;
            return { .Program = *program, .Pipeline = it->second.Pipeline };
        }

        Ref<Pipeline> pipeline;
        try
        {
            pipeline = m_CreatePipeline(*program, key.Blend, key.DoubleSided);
        } catch (const std::exception& e)
        {
            Report(asset, e.what());
        }

        m_Pipelines.insert_or_assign(key, PipelineEntry{ .Program = *program, .Pipeline = pipeline });
        if (!pipeline)
            return error;

        return { .Program = *program, .Pipeline = pipeline };
    }

    void MaterialShaderCache::ApplyParameters(Material& material, const MaterialAsset& asset,
                                              const Shader& program) const
    {
        const MaterialData& data = asset.GetData();

        for (const ShaderProperty& property : asset.GetShader()->GetProperties())
        {
            const MaterialValue value = ResolveMaterialValue(data, property);

            if (property.Type == ShaderPropertyType::Texture)
            {
                if (!HasTexture(program, property.Name)) continue;

                const UUID handle = std::get<MaterialTexture>(value).Handle;
                const TextureAsset* texture = handle.IsSet() ? asset.FindTexture(handle) : nullptr;
                const Ref<Texture2D>& fallback = property.IsNormalMap ? m_FlatNormalTexture : m_WhiteTexture;
                material.Set(property.Name, texture != nullptr ? texture->GetTexture() : fallback);
                continue;
            }

            if (!HasValue(program, property.Name)) continue;

            switch (property.Type)
            {
                case ShaderPropertyType::Int:     material.Set(property.Name, std::get<i32>(value));       break;
                case ShaderPropertyType::Float:   material.Set(property.Name, std::get<f32>(value));       break;
                case ShaderPropertyType::Vector2: material.Set(property.Name, std::get<glm::vec2>(value)); break;
                case ShaderPropertyType::Vector3: material.Set(property.Name, std::get<glm::vec3>(value)); break;
                case ShaderPropertyType::Vector4: material.Set(property.Name, std::get<glm::vec4>(value)); break;
                case ShaderPropertyType::Color:
                {
                    glm::vec4 color = std::get<glm::vec4>(value);
                    if (m_LinearizeColors)
                        color = SrgbToLinear(color);

                    if (property.HasAlpha)
                        material.Set(property.Name, color);
                    else
                        material.Set(property.Name, glm::vec3(color));
                    break;
                }
                case ShaderPropertyType::Texture:
                    break;
            }
        }
    }

    void MaterialShaderCache::Evict()
    {
        std::erase_if(m_Pipelines, [](const auto& entry) { return entry.second.Program.expired(); });
    }

    void MaterialShaderCache::Report(const MaterialAsset& asset, const std::string_view problem)
    {
        const u64 revision = asset.GetShader() ? asset.GetShader()->GetRevision() : 0;

        const auto [it, inserted] = m_Reported.try_emplace(asset.GetHandle(), revision);
        if (!inserted && it->second == revision) return;
        it->second = revision;

        AssetMetadata metadata;
        const std::string name = AssetRegistry::TryGetMetadata(asset.GetHandle(), metadata)
                               ? ToGenericUtf8(metadata.Path)
                               : asset.GetHandle().IsSet() ? std::format("{:016x}", static_cast<u64>(asset.GetHandle()))
                                                           : std::string("the default material");

        CORE_ERROR("{}: '{}' is drawn magenta, {}", m_RendererName, name, problem);
    }
}
