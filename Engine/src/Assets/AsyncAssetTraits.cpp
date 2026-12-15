#include "Assets/AsyncAssetTraits.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Model.h"
#include "Engine/Assets/SpriteSheet.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/RuntimePaths.h"
#include "Engine/Core/Utf8.h"
#include "Engine/Text/Font.h"
#include "Engine/Text/FontAtlasFile.h"

#include <glm/gtc/packing.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr UUID BuiltInFont{ 0 };

        Ref<Texture2D> s_Fallback;
        Ref<Texture2D> s_BlackTexture;

        fs::path GetBuiltInFontPath()
        {
            return RuntimePaths::GetDataDirectory() / "fonts" / "inter_regular.ttf";
        }

        const Ref<Texture2D>& Fallback()
        {
            if (!s_Fallback)
            {
                constexpr std::array<std::byte, 4> magenta{ std::byte{ 255 }, std::byte{ 0 },
                                                            std::byte{ 255 }, std::byte{ 255 } };
                s_Fallback = Texture2D::Create(1, 1, magenta,
                                               { .Filter = TextureFilter::Nearest, .GenerateMips = false });
            }
            return s_Fallback;
        }

        const Ref<Texture2D>& BlackTexture()
        {
            if (!s_BlackTexture)
            {
                constexpr std::array<std::byte, 4> black{ std::byte{ 0 }, std::byte{ 0 },
                                                          std::byte{ 0 }, std::byte{ 255 } };
                s_BlackTexture = Texture2D::Create(1, 1, black, {
                    .Format       = ImageFormat::RGBA8_UNORM,
                    .Filter       = TextureFilter::Nearest,
                    .GenerateMips = false
                });
            }
            return s_BlackTexture;
        }

        std::vector<std::byte> ToHalfPixels(const EnvironmentImage& image)
        {
            constexpr f32 maxHalf = 65504.0f;

            std::vector<std::byte> bytes(image.Pixels.size() * 4 * sizeof(u16));
            auto* halves = reinterpret_cast<u16*>(bytes.data());

            for (usize i = 0; i < image.Pixels.size(); ++i)
            {
                const glm::vec3 color = glm::min(image.Pixels[i], glm::vec3(maxHalf));
                halves[i * 4 + 0] = glm::packHalf1x16(color.r);
                halves[i * 4 + 1] = glm::packHalf1x16(color.g);
                halves[i * 4 + 2] = glm::packHalf1x16(color.b);
                halves[i * 4 + 3] = glm::packHalf1x16(1.0f);
            }

            return bytes;
        }
    }

    void ReleasePlaceholderTextures()
    {
        s_Fallback.reset();
        s_BlackTexture.reset();
    }

    // Textures

    Ref<TextureAsset> AsyncAssetTraits<TextureAsset>::CreatePlaceholder(const UUID handle)
    {
        return MakeRef<TextureAsset>(handle, Fallback());
    }

    Result<AsyncJob<AsyncAssetTraits<TextureAsset>::Decoded>> AsyncAssetTraits<TextureAsset>::PrepareJob(const UUID handle)
    {
        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Texture2D)
            return Unexpected("{} is not a known texture asset", static_cast<u64>(handle));

        const TextureAssetSettings* stored = metadata.GetSettings<TextureAssetSettings>();
        const TextureSettings settings = stored != nullptr ? GetLoadSettings(*stored) : TextureSettings{};
        const std::optional<usize> modelImage = metadata.IsSubAsset() ? std::optional(metadata.SubIndex)
                                                                      : std::nullopt;

        return [path = metadata.Path, settings, modelImage, source = AssetRegistry::GetSource()]() -> Result<Decoded>
        {
            Result<std::vector<std::byte>> file = source.Read(path);
            if (!file)
                return Unexpected(std::move(file.error()));

            Result<std::vector<std::byte>> encoded = std::vector<std::byte>{};
            if (modelImage)
            {
                const fs::path directory = path.parent_path();
                encoded = ReadModelImage(*file, [&](const fs::path& relative)
                {
                    return source.Read((directory / relative).lexically_normal());
                }, *modelImage);
            } else
                encoded = std::move(file);

            if (!encoded)
                return Unexpected(std::move(encoded.error()));

            auto image = DecodeImage(*encoded, ToGenericUtf8(path));
            if (!image)
                return Unexpected(std::move(image.error()));

            return Decoded{ .Image = std::move(*image), .Settings = settings };
        };
    }

    void AsyncAssetTraits<TextureAsset>::Finish(TextureAsset& asset, Decoded decoded)
    {
        const DecodedImage& image = decoded.Image;
        asset.m_Texture = Texture2D::Create(image.Width, image.Height, image.Pixels, decoded.Settings);
    }

    // Environment maps

    Ref<EnvironmentMapAsset> AsyncAssetTraits<EnvironmentMapAsset>::CreatePlaceholder(const UUID handle)
    {
        return MakeRef<EnvironmentMapAsset>(handle, BlackTexture());
    }

    Result<AsyncJob<AsyncAssetTraits<EnvironmentMapAsset>::Decoded>>
    AsyncAssetTraits<EnvironmentMapAsset>::PrepareJob(const UUID handle)
    {
        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::EnvironmentMap)
            return Unexpected("{} is not a known environment map", static_cast<u64>(handle));

        const auto* settings = metadata.GetSettings<EnvironmentMapSettings>();
        const u32 maxWidth = settings != nullptr ? settings->MaxWidth : EnvironmentMapSettings{}.MaxWidth;

        return [path = metadata.Path, maxWidth, source = AssetRegistry::GetSource()]() -> Result<Decoded>
        {
            const Result<std::vector<std::byte>> file = source.Read(path);
            if (!file)
                return Unexpected(file.error());

            Result<EnvironmentImage> image = DecodeHdrImage(*file, ToGenericUtf8(path));
            if (!image)
                return Unexpected(std::move(image.error()));

            Decoded decoded;
            decoded.SourceSize = { image->Width, image->Height };
            decoded.Image = DownsampleEnvironment(*image, maxWidth);
            decoded.Probe = DownsampleEnvironment(decoded.Image, EnvironmentProbeWidth);
            return decoded;
        };
    }

    void AsyncAssetTraits<EnvironmentMapAsset>::Finish(EnvironmentMapAsset& asset, Decoded decoded)
    {
        const EnvironmentImage& image = decoded.Image;
        asset.m_Texture = Texture2D::Create(image.Width, image.Height, ToHalfPixels(image), {
            .Format       = ImageFormat::RGBA16F,
            .Filter       = TextureFilter::Linear,
            .Wrap         = TextureWrap::Repeat,
            .GenerateMips = true
        });
        asset.m_Probe = std::move(decoded.Probe);
        asset.m_SourceSize = decoded.SourceSize;
    }

    // Fonts

    Ref<FontAsset> AsyncAssetTraits<FontAsset>::CreatePlaceholder(const UUID handle)
    {
        return MakeRef<FontAsset>(handle);
    }

    Result<AsyncJob<FontAtlasData>> AsyncAssetTraits<FontAsset>::PrepareJob(const UUID handle)
    {
        if (AssetRegistry::IsPacked())
        {
            std::string entry = AssetRegistry::FontAtlasEntry(handle);
            if (AssetRegistry::ContainsFile(entry))
            {
                return [entry = std::move(entry), source = AssetRegistry::GetSource()]() -> Result<FontAtlasData>
                {
                    const Result<std::vector<std::byte>> file = source.Read(entry);
                    if (!file)
                        return Unexpected(file.error());
                    return DeserializeFontAtlas(*file);
                };
            }
        }

        if (handle == BuiltInFont)
        {
            return [path = GetBuiltInFontPath()]() -> Result<FontAtlasData>
            {
                const Result<std::vector<std::byte>> file = ReadBinaryFile(path);
                if (!file)
                    return Unexpected(file.error());

                fs::path prebuilt = path;
                prebuilt.replace_extension(FontAtlasExtension);

                return LoadOrBuildFontAtlas(*file, prebuilt, StoredFontAtlas::Prebuilt);
            };
        }

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Font)
            return Unexpected("{} is not a known font", static_cast<u64>(handle));

        return [path = metadata.Path, source = AssetRegistry::GetSource(),
                cached = AssetManager::GetFontCacheFile(handle)]() -> Result<FontAtlasData>
        {
            const Result<std::vector<std::byte>> file = source.Read(path);
            if (!file)
                return Unexpected(file.error());
            return LoadOrBuildFontAtlas(*file, cached, StoredFontAtlas::Cache);
        };
    }

    void AsyncAssetTraits<FontAsset>::Finish(FontAsset& asset, Decoded decoded)
    {
        asset.m_Font = MakeRef<Font>(std::move(decoded));
    }
}
