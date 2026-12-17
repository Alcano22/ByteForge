#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/ShadowSettings.h"
#include "Engine/Renderer/Tonemapping.h"
#include "Engine/Scene/UUID.h"

#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <bit>

namespace ByteForge
{
    inline constexpr const char* RenderPipelineExtension = ".bfrender";

    struct RenderPipelineShadows
    {
        bool Sun = true;
        bool LocalLights = true;
        ShadowSettings Quality;

        bool operator==(const RenderPipelineShadows&) const = default;
    };

    struct RenderPipelineAmbientOcclusion
    {
        bool Enabled = true;
        bool HalfResolution = true;

        bool operator==(const RenderPipelineAmbientOcclusion&) const = default;
    };

    struct RenderPipelineReflections
    {
        static constexpr u32 MinResolution = 64;
        static constexpr u32 MaxResolution = 1024;

        bool Enabled = true;
        u32 Resolution = 256;

        bool operator==(const RenderPipelineReflections&) const = default;
    };

    struct RenderPipelinePostProcessing
    {
        bool Bloom = true;
        AntiAliasingMode MaxAntiAliasing = AntiAliasingMode::TAA;

        bool operator==(const RenderPipelinePostProcessing&) const = default;
    };

    struct RenderPipelineData
    {
        RenderPipelineShadows Shadows;
        RenderPipelineAmbientOcclusion AmbientOcclusion;
        RenderPipelineReflections Reflections;
        bool OpaqueTexture = true;
        RenderPipelinePostProcessing PostProcessing;

        bool operator==(const RenderPipelineData&) const = default;

        [[nodiscard]] RenderPipelineData Sanitized() const
        {
            RenderPipelineData sanitized = *this;
            sanitized.Shadows.Quality = Shadows.Quality.Sanitized();
            sanitized.Reflections.Resolution = std::bit_floor(std::clamp(Reflections.Resolution,
                RenderPipelineReflections::MinResolution, RenderPipelineReflections::MaxResolution));
            return sanitized;
        }

        [[nodiscard]] TonemapSettings Limit(TonemapSettings tonemap) const
        {
            tonemap.Bloom.Enabled = tonemap.Bloom.Enabled && PostProcessing.Bloom;
            if (tonemap.AntiAliasing > PostProcessing.MaxAntiAliasing)
                tonemap.AntiAliasing = PostProcessing.MaxAntiAliasing;
            return tonemap;
        }
    };

    class BYTEFORGE_API RenderPipelineAsset
    {
    public:
        using DataType = RenderPipelineData;

        RenderPipelineAsset(const UUID handle, const RenderPipelineData& data)
            : m_Handle(handle), m_Data(data) {}

        [[nodiscard]] UUID GetHandle() const { return m_Handle; }
        [[nodiscard]] bool IsFileBacked() const { return m_Handle.IsSet(); }

        [[nodiscard]] const RenderPipelineData& GetData() const { return m_Data; }

    private:
        void SetData(const RenderPipelineData& data) { m_Data = data; }

    private:
        template<typename> friend class DocumentStore;

        UUID m_Handle;
        RenderPipelineData m_Data;
    };

    [[nodiscard]] BYTEFORGE_API Result<RenderPipelineData> ParseRenderPipeline(const nlohmann::json& json);
    [[nodiscard]] BYTEFORGE_API nlohmann::json SerializeRenderPipeline(const RenderPipelineData& data);

    [[nodiscard]] BYTEFORGE_API RenderPipelineData ResolveRenderPipeline(UUID pipeline,
                                                                         const ShadowSettings& fallbackShadows);
}
