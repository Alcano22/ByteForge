#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Shader.h"
#include "Engine/Renderer/Texture2D.h"

#include <array>
#include <compare>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace ByteForge
{
    class MaterialShaderCache
    {
    public:
        using PipelineFactory = std::function<Ref<Pipeline>(const Ref<Shader>& program,
                                                            BlendMode blend, bool doubleSided)>;

        struct Resolved
        {
            Ref<Shader> Program;
            Ref<Pipeline> Pipeline;
            bool IsError = false;
        };

        MaterialShaderCache(std::string_view rendererName, ShaderDomain domain, bool entityIds, bool linearizeColors,
                            PipelineFactory createPipeline, const fs::path& errorShader, Ref<Texture2D> whiteTexture);

        [[nodiscard]] Resolved Resolve(const MaterialAsset& asset);

        void ApplyParameters(Material& material, const MaterialAsset& asset, const Shader& program) const;

        void Evict();

        [[nodiscard]] static bool HasTexture(const Shader& program, std::string_view name);

    private:
        void Report(const MaterialAsset& asset, std::string_view problem);

    private:
        struct PipelineKey
        {
            const Shader* Program = nullptr;
            BlendMode Blend = BlendMode::None;
            bool DoubleSided = false;

            auto operator<=>(const PipelineKey&) const = default;
        };

        struct PipelineEntry
        {
            std::weak_ptr<Shader> Program;
            Ref<Pipeline> Pipeline;
        };

        std::string m_RendererName;
        ShaderDomain m_Domain;
        bool m_EntityIds;
        bool m_LinearizeColors;
        PipelineFactory m_CreatePipeline;

        Ref<Shader> m_ErrorShader;
        Ref<Pipeline> m_ErrorPipeline;
        Ref<Texture2D> m_WhiteTexture;
        Ref<Texture2D> m_FlatNormalTexture;

        std::map<PipelineKey, PipelineEntry> m_Pipelines;
        std::unordered_map<UUID, u64> m_Reported;
    };
}
