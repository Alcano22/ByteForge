#include "Engine/Assets/RenderPipeline.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <string>

namespace ByteForge
{
    Result<RenderPipelineData> ParseRenderPipeline(const nlohmann::json& json)
    {
        if (!json.is_object())
            return Unexpected("expected a JSON object");

        try
        {
            RenderPipelineData data;

            if (const auto shadows = json.find("shadows"); shadows != json.end() && shadows->is_object())
            {
                ShadowSettings& quality = data.Shadows.Quality;
                data.Shadows.Sun = shadows->value("sun", data.Shadows.Sun);
                data.Shadows.LocalLights = shadows->value("localLights", data.Shadows.LocalLights);
                quality.Distance = shadows->value("distance", quality.Distance);
                quality.CascadeCount = shadows->value("cascades", quality.CascadeCount);
                quality.Resolution = shadows->value("resolution", quality.Resolution);
                quality.LocalResolution = shadows->value("localResolution", quality.LocalResolution);
            }

            if (const auto occlusion = json.find("ambientOcclusion"); occlusion != json.end() && occlusion->is_object())
            {
                data.AmbientOcclusion.Enabled = occlusion->value("enabled", data.AmbientOcclusion.Enabled);
                data.AmbientOcclusion.HalfResolution = occlusion->value("halfResolution",
                                                                        data.AmbientOcclusion.HalfResolution);
            }

            if (const auto reflections = json.find("reflections"); reflections != json.end() && reflections->is_object())
            {
                data.Reflections.Enabled = reflections->value("enabled", data.Reflections.Enabled);
                data.Reflections.Resolution = reflections->value("resolution", data.Reflections.Resolution);
            }

            data.OpaqueTexture = json.value("opaqueTexture", data.OpaqueTexture);

            if (const auto post = json.find("postProcessing"); post != json.end() && post->is_object())
            {
                RenderPipelinePostProcessing& processing = data.PostProcessing;
                processing.Bloom = post->value("bloom", processing.Bloom);

                const std::string fallback(magic_enum::enum_name(processing.MaxAntiAliasing));
                processing.MaxAntiAliasing = magic_enum::enum_cast<AntiAliasingMode>(
                    post->value("maxAntiAliasing", fallback)).value_or(processing.MaxAntiAliasing);
            }

            return data.Sanitized();
        } catch (const nlohmann::json::exception& e)
        {
            return Unexpected(e.what());
        }
    }

    nlohmann::json SerializeRenderPipeline(const RenderPipelineData& data)
    {
        const ShadowSettings& quality = data.Shadows.Quality;

        return nlohmann::json{
            { "shadows", {
                { "sun",             data.Shadows.Sun         },
                { "localLights",     data.Shadows.LocalLights },
                { "distance",        quality.Distance         },
                { "cascades",        quality.CascadeCount     },
                { "resolution",      quality.Resolution       },
                { "localResolution", quality.LocalResolution  }
            } },
            { "ambientOcclusion", {
                { "enabled",        data.AmbientOcclusion.Enabled        },
                { "halfResolution", data.AmbientOcclusion.HalfResolution }
            } },
            { "reflections", {
                { "enabled",    data.Reflections.Enabled    },
                { "resolution", data.Reflections.Resolution }
            } },
            { "opaqueTexture", data.OpaqueTexture },
            { "postProcessing", {
                { "bloom",           data.PostProcessing.Bloom                                               },
                { "maxAntiAliasing", std::string(magic_enum::enum_name(data.PostProcessing.MaxAntiAliasing)) }
            } }
        };
    }

    RenderPipelineData ResolveRenderPipeline(const UUID pipeline, const ShadowSettings& fallbackShadows)
    {
        AssetMetadata metadata;
        if (pipeline.IsSet() && AssetRegistry::TryGetMetadata(pipeline, metadata) &&
            metadata.Type == AssetType::RenderPipeline)
            return AssetManager::Load<RenderPipelineAsset>(pipeline)->GetData();

        RenderPipelineData fallback;
        fallback.Shadows.Quality = fallbackShadows.Sanitized();
        return fallback;
    }
}
