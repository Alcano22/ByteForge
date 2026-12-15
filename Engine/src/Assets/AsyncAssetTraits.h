#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/EnvironmentMapAsset.h"
#include "Engine/Assets/FontAsset.h"
#include "Engine/Assets/TextureAsset.h"
#include "Assets/AsyncStore.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Renderer/Environment.h"
#include "Engine/Renderer/ImageDecoder.h"
#include "Engine/Renderer/Texture2D.h"
#include "Engine/Text/FontAtlas.h"

#include <glm/glm.hpp>

#include <string_view>

namespace ByteForge
{
    template<>
    struct AsyncAssetTraits<TextureAsset>
    {
        struct Decoded
        {
            DecodedImage Image;
            TextureSettings Settings;
        };

        static constexpr std::string_view Name = "texture";

        [[nodiscard]] static Ref<TextureAsset> CreatePlaceholder(UUID handle);
        [[nodiscard]] static Result<AsyncJob<Decoded>> PrepareJob(UUID handle);
        static void Finish(TextureAsset& asset, Decoded decoded);
    };

    template<>
    struct AsyncAssetTraits<EnvironmentMapAsset>
    {
        struct Decoded
        {
            EnvironmentImage Image;
            EnvironmentImage Probe;
            glm::uvec2 SourceSize{ 0 };
        };

        static constexpr std::string_view Name = "environment map";

        [[nodiscard]] static Ref<EnvironmentMapAsset> CreatePlaceholder(UUID handle);
        [[nodiscard]] static Result<AsyncJob<Decoded>> PrepareJob(UUID handle);
        static void Finish(EnvironmentMapAsset& asset, Decoded decoded);

        static void OnSettled(EnvironmentMapAsset& asset) { ++asset.m_Revision; }
    };

    template<>
    struct AsyncAssetTraits<FontAsset>
    {
        using Decoded = FontAtlasData;

        static constexpr std::string_view Name = "font";

        [[nodiscard]] static Ref<FontAsset> CreatePlaceholder(UUID handle);
        [[nodiscard]] static Result<AsyncJob<Decoded>> PrepareJob(UUID handle);
        static void Finish(FontAsset& asset, Decoded decoded);
    };

    void ReleasePlaceholderTextures();
}
