#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Prefab.h"
#include "Engine/Core/JobSystem.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/RuntimePaths.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneSerializer.h"
#include "Engine/Renderer/ImageDecoder.h"
#include "Engine/Text/FontAtlasFile.h"
#include "Engine/Scripting/Visual/ScriptGraphSerializer.h"

#include <glm/gtc/packing.hpp>
#include <nlohmann/json.hpp>
#include <magic_enum/magic_enum.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <format>
#include <fstream>
#include <future>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace ByteForge
{
    namespace
    {
        struct DecodedTexture
        {
            DecodedImage Image;
            TextureSettings Settings;
            std::string Error;
        };

        struct DecodedEnvironment
        {
            EnvironmentImage Image;
            EnvironmentImage Probe;
            glm::uvec2 SourceSize{ 0 };
            std::string Error;
        };

        struct PendingModel
        {
            AssetMetadata Metadata;
            std::future<Result<ModelData>> Data;
        };

        std::unordered_map<UUID, Ref<TextureAsset>> s_Assets;
        std::unordered_map<UUID, Ref<Sprite>> s_Sprites;
        std::unordered_map<UUID, std::future<DecodedTexture>> s_Pending;
        std::unordered_map<UUID, Ref<PhysicsMaterial2DAsset>> s_PhysicsMaterials2D;
        std::unordered_map<UUID, Ref<PhysicsMaterial3DAsset>> s_PhysicsMaterials3D;
        std::unordered_map<UUID, Ref<AnimationClipAsset>> s_AnimationClips;
        std::unordered_map<UUID, Ref<AnimatorControllerAsset>> s_AnimatorControllers;
        std::unordered_map<UUID, Ref<InputActionsAsset>> s_InputActions;
        std::unordered_map<UUID, Ref<MaterialAsset>> s_Materials;
        std::unordered_map<UUID, Ref<ShaderAsset>> s_Shaders;
        Ref<MaterialAsset> s_DefaultSpriteMaterial;
        Ref<MaterialAsset> s_DefaultMeshMaterial;
        std::unordered_map<UUID, Ref<TilesetAsset>> s_Tilesets;
        std::unordered_map<UUID, Ref<FontAsset>> s_Fonts;
        std::unordered_map<UUID, Ref<const ModelData>> s_Models;
        std::unordered_map<UUID, PendingModel> s_PendingModels;
        std::unordered_map<UUID, Ref<Mesh>> s_Meshes;
        std::unordered_map<UUID, std::vector<UUID>> s_MeshMaterials;
        u64 s_MeshMaterialsRevision = 0;
        std::unordered_map<UUID, Ref<EnvironmentMapAsset>> s_EnvironmentMaps;
        std::unordered_map<UUID, std::future<DecodedEnvironment>> s_PendingEnvironments;
        Ref<Texture2D> s_BlackTexture;
        std::unordered_map<UUID, std::future<Result<FontAtlasData>>> s_PendingFonts;
        fs::path s_FontCacheDirectory;
        Ref<Texture2D> s_Fallback;

        constexpr UUID BuiltInFont{ 0 };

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

        void RequestEnvironmentLoad(const UUID handle, const AssetMetadata& metadata)
        {
            const auto* settings = metadata.GetSettings<EnvironmentMapSettings>();
            const u32 maxWidth = settings != nullptr ? settings->MaxWidth : EnvironmentMapSettings{}.MaxWidth;

            s_PendingEnvironments.insert_or_assign(handle, JobSystem::Submit(
                [path = metadata.Path, maxWidth, source = AssetRegistry::GetSource()]
            {
                DecodedEnvironment result;

                const Result<std::vector<std::byte>> file = source.Read(path);
                if (!file)
                {
                    result.Error = file.error();
                    return result;
                }

                Result<EnvironmentImage> image = DecodeHdrImage(*file, ToGenericUtf8(path));
                if (!image)
                {
                    result.Error = std::move(image.error());
                    return result;
                }

                result.SourceSize = { image->Width, image->Height };
                result.Image = DownsampleEnvironment(*image, maxWidth);
                result.Probe = DownsampleEnvironment(result.Image, EnvironmentProbeWidth);
                return result;
            }));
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

        void RequestLoad(const UUID handle, const AssetMetadata& metadata)
        {
            const TextureAssetSettings* stored = metadata.GetSettings<TextureAssetSettings>();
            const TextureSettings settings = stored != nullptr ? GetLoadSettings(*stored) : TextureSettings{};
            const fs::path path = metadata.Path;
            AssetSource source = AssetRegistry::GetSource();

            const std::optional<usize> modelImage = metadata.IsSubAsset() ? std::optional(metadata.SubIndex)
                                                                          : std::nullopt;

            s_Pending.insert_or_assign(handle, JobSystem::Submit([path, settings, modelImage, source = std::move(source)]
            {
                DecodedTexture result{ .Settings = settings };

                Result<std::vector<std::byte>> file = source.Read(path);
                if (!file)
                {
                    result.Error = std::move(file.error());
                    return result;
                }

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
                {
                    result.Error = std::move(encoded.error());
                    return result;
                }

                if (auto image = DecodeImage(*encoded, ToGenericUtf8(path)))
                    result.Image = std::move(*image);
                else
                    result.Error = std::move(image.error());
                return result;
            }));
        }

        Result<PhysicsMaterial2D> ReadPhysicsMaterial2D(const UUID handle)
        {
            const Result<nlohmann::json> data = AssetRegistry::ReadJson(handle);
            if (!data)
                return Unexpected(data.error());

            if (!data->is_object())
                return Unexpected("expected a JSON object");

            try
            {
                PhysicsMaterial2D material;
                material.Friction = data->value("friction", material.Friction);
                material.Bounciness = data->value("bounciness", material.Bounciness);
                return material;
            } catch (const nlohmann::json::exception& e)
            {
                return Unexpected(e.what());
            }
        }

        Result<> WritePhysicsMaterial2D(const fs::path& path, const PhysicsMaterial2D material)
        {
            const nlohmann::json data{
                { "friction",   material.Friction   },
                { "bounciness", material.Bounciness }
            };

            return WriteJsonFile(path, data);
        }

        PhysicsCombine ReadCombine(const nlohmann::json& data, const char* key)
        {
            return magic_enum::enum_cast<PhysicsCombine>(data.value(key, std::string("Average")))
                .value_or(PhysicsCombine::Average);
        }

        Result<PhysicsMaterial3D> ReadPhysicsMaterial3D(const UUID handle)
        {
            const Result<nlohmann::json> data = AssetRegistry::ReadJson(handle);
            if (!data)
                return Unexpected(data.error());

            if (!data->is_object())
                return Unexpected("expected a JSON object");

            try
            {
                PhysicsMaterial3D material;
                const f32 friction = data->value("friction", material.Friction);
                const f32 bounciness = data->value("bounciness", material.Bounciness);
                material.Friction = std::isfinite(friction) ? std::max(friction, 0.0f) : material.Friction;
                material.Bounciness = std::isfinite(bounciness) ? std::clamp(bounciness, 0.0f, 1.0f) : material.Bounciness;
                material.FrictionCombine = ReadCombine(*data, "frictionCombine");
                material.BounceCombine = ReadCombine(*data, "bounceCombine");
                return material;
            } catch (const nlohmann::json::exception& e)
            {
                return Unexpected(e.what());
            }
        }

        Result<> WritePhysicsMaterial3D(const fs::path& path, const PhysicsMaterial3D& material)
        {
            const nlohmann::json data{
                { "friction",        material.Friction                                            },
                { "bounciness",      material.Bounciness                                          },
                { "frictionCombine", std::string(magic_enum::enum_name(material.FrictionCombine)) },
                { "bounceCombine",   std::string(magic_enum::enum_name(material.BounceCombine))   }
            };

            return WriteJsonFile(path, data);
        }

        Result<AnimationClipData> ReadAnimationClip(const UUID handle)
        {
            const Result<nlohmann::json> data = AssetRegistry::ReadJson(handle);
            if (!data)
                return Unexpected(data.error());

            return ParseAnimationClip(*data);
        }

        Result<AnimatorControllerData> ReadAnimatorController(const UUID handle)
        {
            const Result<nlohmann::json> data = AssetRegistry::ReadJson(handle);
            if (!data)
                return Unexpected(data.error());

            return ParseAnimatorController(*data);
        }

        Result<InputActionsData> ReadInputActions(const UUID handle)
        {
            const Result<nlohmann::json> data = AssetRegistry::ReadJson(handle);
            if (!data)
                return Unexpected(data.error());

            return ParseInputActions(*data);
        }

        Result<MaterialData> ReadMaterial(const UUID handle)
        {
            const Result<nlohmann::json> data = AssetRegistry::ReadJson(handle);
            if (!data)
                return Unexpected(data.error());

            return ParseMaterial(*data);
        }

        void CompileShader(ShaderAsset& asset, const AssetMetadata& metadata)
        {
            const Result<std::vector<std::byte>> bytes = AssetRegistry::Read(asset.GetHandle());
            if (!bytes)
            {
                CORE_ERROR("AssetManager: cannot read shader '{}': {}", ToGenericUtf8(metadata.Path), bytes.error());
                asset.ApplyCompileResult({ .Error = bytes.error() });
                return;
            }

            std::string code(reinterpret_cast<const char*>(bytes->data()), bytes->size());

            ShaderCompileResult result = AssetRegistry::IsPacked()
                ? LoadPrecompiledShaderAsset(asset.GetHandle(), metadata.Path, code)
                : CompileShaderAsset(AssetRegistry::GetAssetRoot() / metadata.Path, std::move(code));

            if (result.State == ShaderAssetState::Failed)
                CORE_ERROR("Shader '{}' cannot be used:\n{}", ToGenericUtf8(metadata.Path), result.Error);

            asset.ApplyCompileResult(std::move(result));
        }

        Result<TilesetData> ReadTileset(const UUID handle)
        {
            const Result<nlohmann::json> data = AssetRegistry::ReadJson(handle);
            if (!data)
                return Unexpected(data.error());

            return ParseTileset(*data);
        }

        Result<ModelData> ReadModel(const AssetMetadata& metadata)
        {
            const Result<std::vector<std::byte>> file = AssetRegistry::ReadFile(metadata.Path);
            if (!file)
                return Unexpected(file.error());

            const fs::path directory = metadata.Path.parent_path();
            const auto* settings = metadata.GetSettings<ModelAssetSettings>();

            return ParseModel(*file, [&directory](const fs::path& relative)
            {
                return AssetRegistry::ReadFile((directory / relative).lexically_normal());
            }, settings != nullptr ? settings->ImportScale : 1.0f);
        }

        UUID FindModelTexture(const AssetMetadata& model, const ModelData& data, const usize index)
        {
            AssetMetadata target;
            if (const auto* settings = model.GetSettings<ModelAssetSettings>())
            {
                if (const auto it = settings->ExtractedTextures.find(static_cast<u32>(index));
                    it != settings->ExtractedTextures.end() && AssetRegistry::TryGetMetadata(it->second, target))
                    return it->second;
            }

            const ModelImageData& image = data.Images[index];
            if (!image.Uri.empty())
                return AssetRegistry::GetHandle((model.Path.parent_path() / PathFromUtf8(image.Uri)).lexically_normal());

            const UUID embedded = GetModelTextureId(model.Handle, index);
            return AssetRegistry::TryGetMetadata(embedded, target) ? embedded : UUID{ 0 };
        }

        MaterialData BuildModelMaterial(const AssetMetadata& model, const ModelData& data,
                                        const usize index, const bool report)
        {
            const ModelMaterialData& material = data.Materials[index];
            MaterialData result = material.Data;

            if (report)
            {
                for (const std::string& warning : material.Warnings)
                    CORE_WARN("Model '{}', material '{}': {}", ToGenericUtf8(model.Path), material.Name, warning);
            }

            for (const ModelTextureSlot& slot : material.Textures)
            {
                if (const UUID texture = FindModelTexture(model, data, slot.Image); texture.IsSet())
                {
                    result.Parameters[slot.Parameter] = MaterialTexture{ .Handle = texture };
                    continue;
                }

                if (!report) continue;

                const ModelImageData& image = data.Images[slot.Image];
                if (image.Uri.empty())
                {
                    CORE_WARN("Model '{}', material '{}': embedded image '{}' is neither PNG nor JPEG",
                              ToGenericUtf8(model.Path), material.Name, image.Name);
                } else
                {
                    CORE_WARN("Model '{}', material '{}': image '{}' is not in the project",
                              ToGenericUtf8(model.Path), material.Name, image.Uri);
                }
            }

            return result;
        }

        void ConfigureModelTextures(const AssetMetadata& metadata, const ModelData& model)
        {
            const auto* stored = metadata.GetSettings<ModelAssetSettings>();
            if (AssetRegistry::IsPacked() || stored == nullptr || stored->TexturesConfigured)
                return;

            bool complete = true;
            for (const ModelImageData& image : model.Images)
            {
                if (image.Uri.empty() || image.Usage == ModelImageUsage::Color) continue;

                const UUID texture = AssetRegistry::GetHandle(
                    (metadata.Path.parent_path() / PathFromUtf8(image.Uri)).lexically_normal());
                AssetMetadata textureMetadata;
                if (!texture.IsSet() || !AssetRegistry::TryGetMetadata(texture, textureMetadata))
                {
                    complete = false;
                    continue;
                }

                const auto* current = textureMetadata.GetSettings<TextureAssetSettings>();
                if (current == nullptr) continue;

                const bool normal = image.Usage == ModelImageUsage::Normal;
                TextureAssetSettings settings = *current;
                if (normal && settings.Type != TextureType::NormalMap)
                    settings.Type = TextureType::NormalMap;
                else if (!normal && settings.Type == TextureType::Default &&
                         settings.Sampling.Format != ImageFormat::RGBA8_UNORM)
                    settings.Sampling.Format = ImageFormat::RGBA8_UNORM;
                else
                    continue;

                AssetRegistry::SetSettings(texture, std::move(settings));
                AssetManager::Reload(texture);
                CORE_INFO("Model '{}': '{}' is used as {}, its texture settings were set up for that",
                          ToGenericUtf8(metadata.Path), image.Uri, normal ? "a normal map" : "a linear data map");
            }

            if (!complete) return;

            ModelAssetSettings settings = *stored;
            settings.TexturesConfigured = true;
            AssetRegistry::SetSettings(metadata.Handle, std::move(settings));
        }

        Ref<const ModelData> StoreModel(const UUID handle, const AssetMetadata& metadata, Result<ModelData> parsed)
        {
            ModelData data;
            if (parsed)
            {
                data = std::move(*parsed);
                ConfigureModelTextures(metadata, data);
            } else
                CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), parsed.error());

            auto model = MakeRef<const ModelData>(std::move(data));
            s_Models.insert_or_assign(handle, model);
            return model;
        }

        std::string MakeFileStem(const std::string_view name, const std::string_view fallback = "Material")
        {
            std::string stem;
            for (const char c : name)
            {
                const bool forbidden = std::iscntrl(static_cast<u8>(c)) != 0 ||
                                       std::string_view(R"(<>:"/\|?*)").find(c) != std::string_view::npos;
                stem.push_back(forbidden ? '_' : c);
            }

            while (!stem.empty() && (stem.back() == ' ' || stem.back() == '.'))
                stem.pop_back();
            return stem.empty() ? std::string(fallback) : stem;
        }

        Result<> WriteBinaryFile(const fs::path& path, const std::span<const std::byte> bytes)
        {
            std::ofstream stream(path, std::ios::binary | std::ios::trunc);
            if (!stream)
                return Unexpected("cannot open the file for writing");

            stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!stream)
                return Unexpected("cannot write the file");
            return {};
        }

        MaterialData ReadModelMaterial(const AssetMetadata& metadata)
        {
            AssetMetadata owner;
            if (AssetRegistry::TryGetMetadata(metadata.Parent, owner))
            {
                const Ref<const ModelData> model = AssetManager::LoadModel(metadata.Parent);
                for (usize i = 0; i < model->Materials.size(); ++i)
                {
                    if (GetModelMaterialId(metadata.Parent, i) == metadata.Handle)
                        return BuildModelMaterial(owner, *model, i, true);
                }
            }

            CORE_ERROR("AssetManager: material '{}' is no longer part of its model", metadata.GetDisplayName());
            return MaterialData{ .Shader = MeshStandardShaderId };
        }

        fs::path MakeUniqueAssetPath(const fs::path& folder, const std::string& stem, const std::string_view extension)
        {
            std::error_code error;
            fs::path path = folder / PathFromUtf8(stem + std::string(extension));
            for (usize i = 1; fs::exists(AssetRegistry::GetAssetRoot() / path, error); ++i)
                path = folder / PathFromUtf8(std::format("{} {}{}", stem, i, extension));
            return path;
        }
    }

    Ref<TextureAsset> AssetManager::LoadTexture2D(const UUID handle)
    {
        if (const auto it = s_Assets.find(handle); it != s_Assets.end())
            return it->second;

        auto asset = MakeRef<TextureAsset>(handle, Fallback());
        s_Assets.emplace(handle, asset);

        AssetMetadata metadata;
        if (AssetRegistry::TryGetMetadata(handle, metadata) && metadata.Type == AssetType::Texture2D)
            RequestLoad(handle, metadata);
        else
        {
            CORE_ERROR("AssetManager: {} is not a known texture asset", static_cast<u64>(handle));
            asset->m_State = AssetLoadState::Failed;
        }

        return asset;
    }

    Ref<TextureAsset> AssetManager::LoadTexture2D(const fs::path& relativePath)
    {
        return LoadTexture2D(AssetRegistry::Import(relativePath));
    }

    Ref<Texture2D> AssetManager::GetLoadedTexture2D(const UUID handle)
    {
        if (!handle.IsSet())
            return nullptr;

        const Ref<TextureAsset> asset = LoadTexture2D(handle);
        return asset->GetState() == AssetLoadState::Loaded ? asset->GetTexture() : nullptr;
    }

    Ref<Sprite> AssetManager::LoadSprite(const UUID handle)
    {
        if (const auto it = s_Sprites.find(handle); it != s_Sprites.end())
            return it->second;

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Sprite)
        {
            CORE_WARN("AssetManager: sprite {} is missing", static_cast<u64>(handle));

            auto missing = MakeRef<TextureAsset>(UUID(0), Fallback());
            missing->m_State = AssetLoadState::Failed;
            return MakeRef<Sprite>(handle, std::move(missing), std::nullopt, glm::vec2(0.5f), 1.0f);
        }

        auto sprite = MakeRef<Sprite>(handle, LoadTexture2D(metadata.Parent), std::nullopt,
                                      glm::vec2(0.5f), DefaultPixelsPerUnit);
        RefreshSprite(*sprite);

        s_Sprites.emplace(handle, sprite);
        return sprite;
    }

    void AssetManager::ReloadSprites(const UUID texture)
    {
        for (const auto& [handle, sprite] : s_Sprites)
        {
            if (sprite->GetTextureAsset()->GetHandle() == texture)
                RefreshSprite(*sprite);
        }
    }

    void AssetManager::RefreshSprite(Sprite& sprite)
    {
        const UUID texture = sprite.GetTextureAsset()->GetHandle();

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(texture, metadata)) return;

        const auto* settings = metadata.GetSettings<TextureAssetSettings>();
        if (settings == nullptr) return;

        sprite.m_PixelsPerUnit = settings->PixelsPerUnit;

        if (sprite.m_Handle == GetSingleSpriteId(texture))
        {
            sprite.m_Rect.reset();
            sprite.m_Pivot = settings->Pivot;
            return;
        }

        const auto region = std::ranges::find(settings->Sprites, sprite.m_Handle, &SpriteRegion::Id);
        if (region == settings->Sprites.end()) return;

        sprite.m_Rect = region->Rect;
        sprite.m_Pivot = region->Pivot;
    }

    void AssetManager::RequestFontLoad(const UUID handle)
    {
        if (AssetRegistry::IsPacked())
        {
            std::string entry = AssetRegistry::FontAtlasEntry(handle);
            if (AssetRegistry::ContainsFile(entry))
            {
                s_PendingFonts.insert_or_assign(handle, JobSystem::Submit(
                    [entry = std::move(entry), source = AssetRegistry::GetSource()]() -> Result<FontAtlasData>
                {
                    const Result<std::vector<std::byte>> file = source.Read(entry);
                    if (!file)
                        return Unexpected(file.error());
                    return DeserializeFontAtlas(*file);
                }));
                return;
            }
        }

        if (handle == BuiltInFont)
        {
            s_PendingFonts.insert_or_assign(handle, JobSystem::Submit([path = GetBuiltInFontPath()]()
                -> Result<FontAtlasData>
            {
                const Result<std::vector<std::byte>> file = ReadBinaryFile(path);
                if (!file)
                    return Unexpected(file.error());

                fs::path prebuilt = path;
                prebuilt.replace_extension(FontAtlasExtension);

                return LoadOrBuildFontAtlas(*file, prebuilt, StoredFontAtlas::Prebuilt);
            }));
            return;
        }

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Font)
        {
            CORE_ERROR("AssetManager: {} is not a known font", static_cast<u64>(handle));
            s_Fonts.at(handle)->m_State = AssetLoadState::Failed;
            return;
        }

        s_PendingFonts.insert_or_assign(handle, JobSystem::Submit(
            [path = metadata.Path, source = AssetRegistry::GetSource(), cached = GetFontCacheFile(handle)]()
                -> Result<FontAtlasData>
        {
            const Result<std::vector<std::byte>> file = source.Read(path);
            if (!file)
                return Unexpected(file.error());
            return LoadOrBuildFontAtlas(*file, cached, StoredFontAtlas::Cache);
        }));
    }

    void AssetManager::FinishFontLoads()
    {
        for (auto it = s_PendingFonts.begin(); it != s_PendingFonts.end();)
        {
            if (it->second.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            {
                ++it;
                continue;
            }

            FontAsset& asset = *s_Fonts.at(it->first);
            Result<FontAtlasData> atlas = it->second.get();
            it = s_PendingFonts.erase(it);

            const u64 handle = static_cast<u64>(asset.GetHandle());
            try
            {
                if (!atlas)
                    throw Error(atlas.error());

                asset.m_Font = MakeRef<Font>(std::move(*atlas));
                asset.m_State = AssetLoadState::Loaded;
            } catch (const std::exception& e)
            {
                if (handle == 0)
                    CORE_ERROR("AssetManager: cannot load the built-in font: {}", e.what());
                else
                    CORE_ERROR("AssetManager: failed to load font {}: {}", handle, e.what());

                if (asset.m_State != AssetLoadState::Loaded)
                    asset.m_State = AssetLoadState::Failed;
            }
        }
    }

    Ref<FontAsset> AssetManager::LoadFont(const UUID handle)
    {
        if (const auto it = s_Fonts.find(handle); it != s_Fonts.end())
            return it->second;

        auto asset = MakeRef<FontAsset>(handle);
        s_Fonts.emplace(handle, asset);

        RequestFontLoad(handle);
        return asset;
    }

    Ref<const ModelData> AssetManager::LoadModel(const UUID handle)
    {
        if (const auto it = s_Models.find(handle); it != s_Models.end())
            return it->second;

        if (const auto it = s_PendingModels.find(handle); it != s_PendingModels.end())
        {
            PendingModel pending = std::move(it->second);
            s_PendingModels.erase(it);
            return StoreModel(handle, pending.Metadata, pending.Data.get());
        }

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Model)
        {
            CORE_WARN("AssetManager: model {} is missing", static_cast<u64>(handle));

            auto empty = MakeRef<const ModelData>();
            s_Models.emplace(handle, empty);
            return empty;
        }

        return StoreModel(handle, metadata, ReadModel(metadata));
    }

    void AssetManager::PrefetchModel(const UUID handle)
    {
        if (s_Models.contains(handle) || s_PendingModels.contains(handle)) return;

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Model) return;

        s_PendingModels.emplace(handle, PendingModel{
            .Metadata = metadata,
            .Data     = JobSystem::Submit([metadata] { return ReadModel(metadata); })
        });
    }

    bool AssetManager::IsModelLoaded(const UUID handle) { return s_Models.contains(handle); }

    Ref<Mesh> AssetManager::LoadMesh(const UUID handle)
    {
        if (const auto it = s_Meshes.find(handle); it != s_Meshes.end())
            return it->second;

        Ref<Mesh> mesh;
        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Mesh)
            CORE_WARN("AssetManager: mesh {} is missing", static_cast<u64>(handle));
        else
        {
            const Ref<const ModelData> model = LoadModel(metadata.Parent);
            for (usize i = 0; i < model->Meshes.size(); ++i)
            {
                if (GetModelMeshId(metadata.Parent, i) != handle) continue;

                const ModelMeshData& data = model->Meshes[i];
                if (data.Indices.empty())
                    CORE_WARN("AssetManager: mesh '{}' has no triangles", data.Name);
                else
                    mesh = CreateMesh(data.Vertices, data.Indices, data.Submeshes);
                break;
            }
        }

        s_Meshes.emplace(handle, mesh);
        return mesh;
    }

    Ref<const ModelMeshData> AssetManager::LoadMeshData(const UUID handle)
    {
        AssetMetadata metadata;
        if (!handle.IsSet() || !AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Mesh)
            return nullptr;

        const Ref<const ModelData> model = LoadModel(metadata.Parent);
        for (usize i = 0; i < model->Meshes.size(); ++i)
        {
            if (GetModelMeshId(metadata.Parent, i) == handle)
                return Ref<const ModelMeshData>(model, &model->Meshes[i]);
        }
        return nullptr;
    }

    std::span<const UUID> AssetManager::GetMeshMaterials(const UUID mesh)
    {
        if (s_MeshMaterialsRevision != AssetRegistry::GetRevision())
        {
            s_MeshMaterials.clear();
            s_MeshMaterialsRevision = AssetRegistry::GetRevision();
        }

        if (const auto it = s_MeshMaterials.find(mesh); it != s_MeshMaterials.end())
            return it->second;

        std::vector<UUID> materials;

        AssetMetadata metadata;
        AssetMetadata owner;
        if (AssetRegistry::TryGetMetadata(mesh, metadata) && metadata.Type == AssetType::Mesh && metadata.IsSubAsset() &&
            AssetRegistry::TryGetMetadata(metadata.Parent, owner))
        {
            const auto* settings = owner.GetSettings<ModelAssetSettings>();
            const Ref<const ModelData> model = LoadModel(metadata.Parent);

            for (usize i = 0; i < model->Meshes.size(); ++i)
            {
                if (GetModelMeshId(metadata.Parent, i) != mesh) continue;

                for (const std::optional<usize>& index : model->Meshes[i].SubmeshMaterials)
                {
                    UUID material{ 0 };
                    if (index)
                    {
                        material = GetModelMaterialId(metadata.Parent, *index);

                        AssetMetadata target;
                        if (settings != nullptr)
                        {
                            if (const auto remap = settings->RemappedMaterials.find(static_cast<u32>(*index));
                                remap != settings->RemappedMaterials.end() &&
                                AssetRegistry::TryGetMetadata(remap->second, target) && target.Type == AssetType::Material)
                                material = remap->second;
                        }
                    }
                    materials.push_back(material);
                }
                break;
            }
        }

        return s_MeshMaterials.insert_or_assign(mesh, std::move(materials)).first->second;
    }

    Result<usize> AssetManager::ExtractModelMaterials(const UUID handle)
    {
        if (AssetRegistry::IsPacked())
            return Unexpected("materials can only be extracted in the editor");

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Model)
            return Unexpected("{} is not a model", static_cast<u64>(handle));

        const Ref<const ModelData> model = LoadModel(handle);
        if (model->Materials.empty())
            return Unexpected("'{}' has no materials", ToGenericUtf8(metadata.Path));

        const auto* stored = metadata.GetSettings<ModelAssetSettings>();
        ModelAssetSettings settings = stored != nullptr ? *stored : ModelAssetSettings{};

        const fs::path folder = metadata.Path.parent_path() / PathFromUtf8(ToUtf8(metadata.Path.stem()) + " Materials");
        std::error_code error;
        fs::create_directories(AssetRegistry::GetAssetRoot() / folder, error);
        if (error)
            return Unexpected("cannot create '{}': {}", ToGenericUtf8(folder), error.message());

        usize extracted = 0;
        std::string failure;
        for (usize i = 0; i < model->Materials.size(); ++i)
        {
            const auto index = static_cast<u32>(i);

            AssetMetadata existing;
            if (const auto it = settings.RemappedMaterials.find(index);
                it != settings.RemappedMaterials.end() && AssetRegistry::TryGetMetadata(it->second, existing))
                continue;

            const fs::path path = MakeUniqueAssetPath(folder, MakeFileStem(model->Materials[i].Name), MaterialExtension);
            const MaterialData data = BuildModelMaterial(metadata, *model, i, false);

            if (const auto written = WriteJsonFile(AssetRegistry::GetAssetRoot() / path, SerializeMaterial(data)); !written)
            {
                failure = std::format("cannot write '{}': {}", ToGenericUtf8(path), written.error());
                break;
            }

            const UUID material = AssetRegistry::Import(path);
            if (!material.IsSet())
            {
                failure = std::format("cannot import '{}'", ToGenericUtf8(path));
                break;
            }

            settings.RemappedMaterials[index] = material;
            ++extracted;
        }

        if (extracted > 0)
            AssetRegistry::SetSettings(handle, std::move(settings));
        s_MeshMaterials.clear();

        if (!failure.empty())
            return Unexpected(std::move(failure));
        return extracted;
    }

    Result<usize> AssetManager::ExtractModelTextures(const UUID handle)
    {
        if (AssetRegistry::IsPacked())
            return Unexpected("textures can only be extracted in the editor");

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Model)
            return Unexpected("{} is not a model", static_cast<u64>(handle));

        const Result<std::vector<std::byte>> file = AssetRegistry::ReadFile(metadata.Path);
        if (!file)
            return Unexpected(file.error());

        const Ref<const ModelData> model = LoadModel(handle);
        const auto* stored = metadata.GetSettings<ModelAssetSettings>();
        ModelAssetSettings settings = stored != nullptr ? *stored : ModelAssetSettings{};

        const fs::path directory = metadata.Path.parent_path();
        const ModelFileReader readFile = [&directory](const fs::path& relative)
        {
            return AssetRegistry::ReadFile((directory / relative).lexically_normal());
        };

        const fs::path folder = directory / PathFromUtf8(ToUtf8(metadata.Path.stem()) + " Textures");

        usize extracted = 0;
        std::string failure;
        for (usize i = 0; i < model->Images.size(); ++i)
        {
            const ModelImageData& image = model->Images[i];
            if (!image.Uri.empty() || image.Extension.empty()) continue;

            const auto index = static_cast<u32>(i);
            AssetMetadata existing;
            if (const auto it = settings.ExtractedTextures.find(index);
                it != settings.ExtractedTextures.end() && AssetRegistry::TryGetMetadata(it->second, existing))
                continue;

            const Result<std::vector<std::byte>> bytes = ReadModelImage(*file, readFile, i);
            if (!bytes)
            {
                failure = std::format("cannot read image '{}': {}", image.Name, bytes.error());
                break;
            }

            std::error_code error;
            fs::create_directories(AssetRegistry::GetAssetRoot() / folder, error);
            if (error)
            {
                failure = std::format("cannot create '{}': {}", ToGenericUtf8(folder), error.message());
                break;
            }

            const fs::path path = MakeUniqueAssetPath(folder, MakeFileStem(image.Name, "Texture"), image.Extension);
            if (const Result<> written = WriteBinaryFile(AssetRegistry::GetAssetRoot() / path, *bytes); !written)
            {
                failure = std::format("cannot write '{}': {}", ToGenericUtf8(path), written.error());
                break;
            }

            const UUID texture = AssetRegistry::Import(path);
            if (!texture.IsSet())
            {
                failure = std::format("cannot import '{}'", ToGenericUtf8(path));
                break;
            }

            AssetRegistry::SetSettings(texture, GetModelTextureSettings(image.Usage));
            settings.ExtractedTextures[index] = texture;
            ++extracted;
        }

        if (extracted > 0)
        {
            AssetRegistry::SetSettings(handle, std::move(settings));
            Reload(handle);
        }

        if (!failure.empty())
            return Unexpected(std::move(failure));
        return extracted;
    }

    Ref<EnvironmentMapAsset> AssetManager::LoadEnvironmentMap(const UUID handle)
    {
        if (const auto it = s_EnvironmentMaps.find(handle); it != s_EnvironmentMaps.end())
            return it->second;

        auto asset = MakeRef<EnvironmentMapAsset>(handle, BlackTexture());
        s_EnvironmentMaps.emplace(handle, asset);

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::EnvironmentMap)
        {
            CORE_ERROR("AssetManager: {} is not a known environment map", static_cast<u64>(handle));
            asset->m_State = AssetLoadState::Failed;
        } else
            RequestEnvironmentLoad(handle, metadata);

        return asset;
    }

    Ref<PhysicsMaterial2DAsset> AssetManager::LoadPhysicsMaterial2D(const UUID handle)
    {
        if (const auto it = s_PhysicsMaterials2D.find(handle); it != s_PhysicsMaterials2D.end())
            return it->second;

        auto asset = MakeRef<PhysicsMaterial2DAsset>(handle, PhysicsMaterial2D{});
        s_PhysicsMaterials2D.emplace(handle, asset);

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::PhysicsMaterial2D)
        {
            CORE_ERROR("AssetManager: {} is not a known physics material", static_cast<u64>(handle));
            return asset;
        }

        if (auto material = ReadPhysicsMaterial2D(handle))
            asset->m_Material = *material;
        else
            CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), material.error());

        return asset;
    }

    void AssetManager::SetPhysicsMaterial2D(const UUID handle, const PhysicsMaterial2D& material)
    {
        LoadPhysicsMaterial2D(handle)->m_Material = material;
    }

    bool AssetManager::SavePhysicsMaterial2D(const UUID handle)
    {
        const auto it = s_PhysicsMaterials2D.find(handle);
        AssetMetadata metadata;
        if (it == s_PhysicsMaterials2D.end() || !AssetRegistry::TryGetMetadata(handle, metadata))
            return false;

        const fs::path path = AssetRegistry::GetAssetRoot() / metadata.Path;
        if (const auto written = WritePhysicsMaterial2D(path, it->second->m_Material); !written)
        {
            CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), written.error());
            return false;
        }

        return true;
    }

    Result<UUID> AssetManager::CreatePhysicsMaterial2D(const fs::path& relativePath)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        if (const auto written = WritePhysicsMaterial2D(path, PhysicsMaterial2D{}); !written)
            return Unexpected(written.error());

        return AssetRegistry::Import(relativePath);
    }

    Ref<PhysicsMaterial3DAsset> AssetManager::LoadPhysicsMaterial3D(const UUID handle)
    {
        if (const auto it = s_PhysicsMaterials3D.find(handle); it != s_PhysicsMaterials3D.end())
            return it->second;

        auto asset = MakeRef<PhysicsMaterial3DAsset>(handle, PhysicsMaterial3D{});
        s_PhysicsMaterials3D.emplace(handle, asset);

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::PhysicsMaterial3D)
        {
            CORE_ERROR("AssetManager: {} is not a known 3D physics material", static_cast<u64>(handle));
            return asset;
        }

        if (auto material = ReadPhysicsMaterial3D(handle))
            asset->m_Material = *material;
        else
            CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), material.error());

        return asset;
    }

    void AssetManager::SetPhysicsMaterial3D(const UUID handle, const PhysicsMaterial3D& material)
    {
        LoadPhysicsMaterial3D(handle)->m_Material = material;
    }

    bool AssetManager::SavePhysicsMaterial3D(const UUID handle)
    {
        const auto it = s_PhysicsMaterials3D.find(handle);
        AssetMetadata metadata;
        if (it == s_PhysicsMaterials3D.end() || !AssetRegistry::TryGetMetadata(handle, metadata))
            return false;

        const fs::path path = AssetRegistry::GetAssetRoot() / metadata.Path;
        if (const auto written = WritePhysicsMaterial3D(path, it->second->m_Material); !written)
        {
            CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), written.error());
            return false;
        }
        return true;
    }

    Result<UUID> AssetManager::CreatePhysicsMaterial3D(const fs::path& relativePath)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        if (const auto written = WritePhysicsMaterial3D(path, PhysicsMaterial3D{}); !written)
            return Unexpected(written.error());

        return AssetRegistry::Import(relativePath);
    }

    Result<UUID> AssetManager::CreateScriptGraph(const fs::path& relativePath)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        ScriptGraph graph;
        graph.AddNode(EventNode{ GraphEvent::OnCreate }, { 0.0f, 0.0f });
        graph.AddNode(EventNode{ GraphEvent::OnUpdate }, { 0.0f, 200.0f });

        if (const auto saved = SaveScriptGraph(graph, path); !saved)
            return Unexpected(saved.error());

        return AssetRegistry::Import(relativePath);
    }

    Ref<AnimationClipAsset> AssetManager::LoadAnimationClip(const UUID handle)
    {
        if (const auto it = s_AnimationClips.find(handle); it != s_AnimationClips.end())
            return it->second;

        AnimationClipData data;

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::AnimationClip)
            CORE_ERROR("AssetManager: {} is not a known animation clip", static_cast<u64>(handle));
        else if (auto parsed = ReadAnimationClip(handle))
            data = std::move(*parsed);
        else
            CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), parsed.error());

        auto asset = MakeRef<AnimationClipAsset>(handle, std::move(data));
        s_AnimationClips.emplace(handle, asset);
        return asset;
    }

    void AssetManager::SetAnimationClip(const UUID handle, AnimationClipData clip)
    {
        LoadAnimationClip(handle)->SetData(std::move(clip));
    }

    bool AssetManager::SaveAnimationClip(const UUID handle)
    {
        const auto it = s_AnimationClips.find(handle);
        AssetMetadata metadata;
        if (it == s_AnimationClips.end() || !AssetRegistry::TryGetMetadata(handle, metadata))
            return false;

        const fs::path path = AssetRegistry::GetAssetRoot() / metadata.Path;
        if (const auto written = WriteJsonFile(path, SerializeAnimationClip(it->second->GetData())); !written)
        {
            CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), written.error());
            return false;
        }

        return true;
    }

    Result<UUID> AssetManager::CreateAnimationClip(const fs::path& relativePath)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        if (const auto written = WriteJsonFile(path, SerializeAnimationClip(AnimationClipData{})); !written)
            return Unexpected(written.error());

        return AssetRegistry::Import(relativePath);
    }

    Ref<AnimatorControllerAsset> AssetManager::LoadAnimatorController(const UUID handle)
    {
        if (const auto it = s_AnimatorControllers.find(handle); it != s_AnimatorControllers.end())
            return it->second;

        AnimatorControllerData data;

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::AnimatorController)
            CORE_ERROR("AssetManager: {} is not a known animator controller", static_cast<u64>(handle));
        else if (auto parsed = ReadAnimatorController(handle))
            data = std::move(*parsed);
        else
            CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), parsed.error());

        auto asset = MakeRef<AnimatorControllerAsset>(handle, std::move(data));
        s_AnimatorControllers.emplace(handle, asset);
        return asset;
    }

    void AssetManager::SetAnimatorController(const UUID handle, AnimatorControllerData controller)
    {
        LoadAnimatorController(handle)->SetData(std::move(controller));
    }

    bool AssetManager::SaveAnimatorController(const UUID handle)
    {
        const auto it = s_AnimatorControllers.find(handle);
        AssetMetadata metadata;
        if (it == s_AnimatorControllers.end() || !AssetRegistry::TryGetMetadata(handle, metadata))
            return false;

        const fs::path path = AssetRegistry::GetAssetRoot() / metadata.Path;
        if (const auto written = WriteJsonFile(path, SerializeAnimatorController(it->second->GetData())); !written)
        {
            CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), written.error());
            return false;
        }

        return true;
    }

    Result<UUID> AssetManager::CreateAnimatorController(const fs::path& relativePath)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        if (const auto written = WriteJsonFile(path, SerializeAnimatorController(AnimatorControllerData{})); !written)
            return Unexpected(written.error());

        return AssetRegistry::Import(relativePath);
    }

    Ref<InputActionsAsset> AssetManager::LoadInputActions(const UUID handle)
    {
        if (const auto it = s_InputActions.find(handle); it != s_InputActions.end())
            return it->second;

        InputActionsData data;

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::InputActions)
            CORE_ERROR("AssetManager: {} is not a known input actions asset", static_cast<u64>(handle));
        else if (auto parsed = ReadInputActions(handle))
            data = std::move(*parsed);
        else
            CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), parsed.error());

        auto asset = MakeRef<InputActionsAsset>(handle, std::move(data));
        s_InputActions.emplace(handle, asset);
        return asset;
    }

    void AssetManager::SetInputActions(const UUID handle, InputActionsData data)
    {
        LoadInputActions(handle)->m_Data = std::move(data);
    }

    bool AssetManager::SaveInputActions(const UUID handle)
    {
        const auto it = s_InputActions.find(handle);
        AssetMetadata metadata;
        if (it == s_InputActions.end() || !AssetRegistry::TryGetMetadata(handle, metadata))
            return false;

        const InputActionsData& data = it->second->GetData();
        if (const Result<> valid = ValidateInputActions(data); !valid)
        {
            CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), valid.error());
            return false;
        }

        const fs::path path = AssetRegistry::GetAssetRoot() / metadata.Path;
        if (const auto written = WriteJsonFile(path, SerializeInputActions(data)); !written)
        {
            CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), written.error());
            return false;
        }

        return true;
    }

    Result<UUID> AssetManager::CreateInputActions(const fs::path& relativePath)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        if (const auto written = WriteJsonFile(path, SerializeInputActions(MakeDefaultInputActions())); !written)
            return Unexpected(written.error());

        return AssetRegistry::Import(relativePath);
    }

    Ref<MaterialAsset> AssetManager::LoadMaterial(const UUID handle)
    {
        if (const auto it = s_Materials.find(handle); it != s_Materials.end())
            return it->second;

        MaterialData data;

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Material)
            CORE_ERROR("AssetManager: {} is not a known material", static_cast<u64>(handle));
        else if (metadata.IsSubAsset())
            data = ReadModelMaterial(metadata);
        else if (auto parsed = ReadMaterial(handle))
            data = std::move(*parsed);
        else
            CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), parsed.error());

        auto asset = MakeRef<MaterialAsset>(handle, std::move(data));
        s_Materials.emplace(handle, asset);

        ResolveMaterial(*asset);
        return asset;
    }

    void AssetManager::SetMaterial(const UUID handle, MaterialData data)
    {
        const Ref<MaterialAsset> material = LoadMaterial(handle);
        material->SetData(std::move(data));
        ResolveMaterial(*material);
    }

    bool AssetManager::SaveMaterial(const UUID handle)
    {
        const auto it = s_Materials.find(handle);
        AssetMetadata metadata;
        if (it == s_Materials.end() || !AssetRegistry::TryGetMetadata(handle, metadata))
            return false;

        const fs::path path = AssetRegistry::GetAssetRoot() / metadata.Path;
        if (const auto written = WriteJsonFile(path, SerializeMaterial(it->second->GetData())); !written)
        {
            CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), written.error());
            return false;
        }

        return true;
    }

    Result<UUID> AssetManager::CreateMaterial(const fs::path& relativePath)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        if (const auto written = WriteJsonFile(path, SerializeMaterial(MaterialData{})); !written)
            return Unexpected(written.error());

        return AssetRegistry::Import(relativePath);
    }

    const Ref<MaterialAsset>& AssetManager::GetDefaultMaterial(const ShaderDomain domain)
    {
        const bool mesh = domain == ShaderDomain::Mesh;
        Ref<MaterialAsset>& material = mesh ? s_DefaultMeshMaterial : s_DefaultSpriteMaterial;

        if (!material)
        {
            material = MakeRef<MaterialAsset>(UUID(0), MaterialData{
                .Shader = mesh ? MeshStandardShaderId : SpriteUnlitShaderId
            });
            ResolveMaterial(*material);
        }
        return material;
    }

    void AssetManager::ResolveMaterial(MaterialAsset& material)
    {
        const MaterialData& data = material.m_Data;
        material.m_Shader = data.Shader.IsSet() ? LoadShader(data.Shader) : nullptr;

        material.m_Textures.clear();
        for (const auto& [name, value] : data.Parameters)
        {
            const auto* texture = std::get_if<MaterialTexture>(&value);
            if (texture != nullptr && texture->Handle.IsSet())
                material.m_Textures.try_emplace(texture->Handle, LoadTexture2D(texture->Handle));
        }
    }

    Ref<ShaderAsset> AssetManager::LoadShader(const UUID handle)
    {
        if (const auto it = s_Shaders.find(handle); it != s_Shaders.end())
            return it->second;

        auto asset = MakeRef<ShaderAsset>(handle);
        s_Shaders.emplace(handle, asset);

        if (const BuiltInShader* builtIn = FindBuiltInShader(handle))
        {
            asset->ApplyCompileResult(CompileBuiltInShaderAsset(*builtIn));
            if (asset->GetState() == ShaderAssetState::Failed)
                CORE_ERROR("Built-in shader '{}' cannot be used:\n{}", builtIn->File, asset->GetError());
            return asset;
        }

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Shader)
        {
            CORE_ERROR("AssetManager: {} is not a known shader", static_cast<u64>(handle));
            asset->ApplyCompileResult({ .Error = "not a known shader asset" });
            return asset;
        }

        CompileShader(*asset, metadata);
        return asset;
    }

    Result<UUID> AssetManager::CreateShader(const fs::path& relativePath, const ShaderDomain domain)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        if (const auto written = WriteFileAtomic(path, GetShaderTemplate(domain)); !written)
            return Unexpected(written.error());

        return AssetRegistry::Import(relativePath);
    }

    Ref<TilesetAsset> AssetManager::LoadTileset(const UUID handle)
    {
        if (const auto it = s_Tilesets.find(handle); it != s_Tilesets.end())
            return it->second;

        TilesetData data;

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Tileset)
            CORE_ERROR("AssetManager: {} is not a known tileset", static_cast<u64>(handle));
        else if (auto parsed = ReadTileset(handle))
            data = std::move(*parsed);
        else
            CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), parsed.error());

        auto asset = MakeRef<TilesetAsset>(handle, std::move(data));
        s_Tilesets.emplace(handle, asset);
        return asset;
    }

    void AssetManager::SetTileset(const UUID handle, TilesetData data)
    {
        LoadTileset(handle)->SetData(std::move(data));
    }

    bool AssetManager::SaveTileset(const UUID handle)
    {
        const auto it = s_Tilesets.find(handle);
        AssetMetadata metadata;
        if (it == s_Tilesets.end() || !AssetRegistry::TryGetMetadata(handle, metadata))
            return false;

        const TilesetData& data = it->second->GetData();
        if (const Result<> valid = ValidateTileset(data); !valid)
        {
            CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), valid.error());
            return false;
        }

        const fs::path path = AssetRegistry::GetAssetRoot() / metadata.Path;
        if (const auto written = WriteJsonFile(path, SerializeTileset(data)); !written)
        {
            CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), written.error());
            return false;
        }

        return true;
    }

    Result<UUID> AssetManager::CreateTileset(const fs::path& relativePath)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        if (const auto written = WriteJsonFile(path, SerializeTileset(TilesetData{})); !written)
            return Unexpected(written.error());

        return AssetRegistry::Import(relativePath);
    }

    Result<UUID> AssetManager::CreateScene(const fs::path& relativePath)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        try
        {
            Scene scene;
            SceneSerializer::SerializeToFile(scene, path);
        } catch (const std::exception& e)
        {
            return Unexpected(e.what());
        }

        return AssetRegistry::Import(relativePath);
    }

    void AssetManager::Reload(const UUID handle)
    {
        if (const BuiltInShader* builtIn = FindBuiltInShader(handle))
        {
            if (const auto it = s_Shaders.find(handle); it != s_Shaders.end())
                it->second->ApplyCompileResult(CompileBuiltInShaderAsset(*builtIn));
            return;
        }

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata)) return;

        if (metadata.Type == AssetType::Model)
        {
            s_PendingModels.erase(handle);
            s_Models.erase(handle);
            s_MeshMaterials.clear();
            for (const UUID child : AssetRegistry::GetSubAssets(handle))
            {
                s_Meshes.erase(child);

                AssetMetadata childMetadata;
                if (!AssetRegistry::TryGetMetadata(child, childMetadata)) continue;

                if (const auto it = s_Materials.find(child); it != s_Materials.end())
                {
                    it->second->SetData(ReadModelMaterial(childMetadata));
                    ResolveMaterial(*it->second);
                }

                if (s_Assets.contains(child))
                    RequestLoad(child, childMetadata);
            }
            return;
        }

        for (const auto& [spriteHandle, sprite] : s_Sprites)
        {
            if (sprite->GetTextureAsset()->GetHandle() == handle)
                RefreshSprite(*sprite);
        }

        if (s_Assets.contains(handle))
            RequestLoad(handle, metadata);

        if (s_Fonts.contains(handle))
            RequestFontLoad(handle);

        if (s_EnvironmentMaps.contains(handle))
            RequestEnvironmentLoad(handle, metadata);

        if (const auto it = s_PhysicsMaterials2D.find(handle); it != s_PhysicsMaterials2D.end())
        {
            if (auto material = ReadPhysicsMaterial2D(handle))
                it->second->m_Material = *material;
            else
                CORE_ERROR("AssetManager: cannot reload '{}': {}", ToGenericUtf8(metadata.Path), material.error());
        }

        if (const auto it = s_PhysicsMaterials3D.find(handle); it != s_PhysicsMaterials3D.end())
        {
            if (auto material = ReadPhysicsMaterial3D(handle))
                it->second->m_Material = *material;
            else
                CORE_ERROR("AssetManager: cannot reload '{}': {}", ToGenericUtf8(metadata.Path), material.error());
        }

        if (const auto it = s_AnimationClips.find(handle); it != s_AnimationClips.end())
        {
            if (auto clip = ReadAnimationClip(handle))
                it->second->SetData(std::move(*clip));
            else
                CORE_ERROR("AssetManager: cannot reload '{}': {}", ToGenericUtf8(metadata.Path), clip.error());
        }

        if (const auto it = s_AnimatorControllers.find(handle); it != s_AnimatorControllers.end())
        {
            if (auto controller = ReadAnimatorController(handle))
                it->second->SetData(std::move(*controller));
            else
                CORE_ERROR("AssetManager: cannot reload '{}': {}", ToGenericUtf8(metadata.Path), controller.error());
        }

        if (const auto it = s_InputActions.find(handle); it != s_InputActions.end())
        {
            if (auto actions = ReadInputActions(handle))
                it->second->m_Data = std::move(*actions);
            else
                CORE_ERROR("AssetManager: cannot reload '{}': {}", ToGenericUtf8(metadata.Path), actions.error());
        }

        if (const auto it = s_Materials.find(handle); it != s_Materials.end())
        {
            if (auto material = ReadMaterial(handle))
            {
                it->second->SetData(std::move(*material));
                ResolveMaterial(*it->second);
            } else
                CORE_ERROR("AssetManager: cannot reload '{}': {}", ToGenericUtf8(metadata.Path), material.error());
        }

        if (const auto it = s_Tilesets.find(handle); it != s_Tilesets.end())
        {
            if (auto tileset = ReadTileset(handle))
                it->second->SetData(std::move(*tileset));
            else
                CORE_ERROR("AssetManager: cannot reload '{}': {}", ToGenericUtf8(metadata.Path), tileset.error());
        }

        if (const auto it = s_Shaders.find(handle); it != s_Shaders.end())
            CompileShader(*it->second, metadata);
    }

    void AssetManager::ReloadChanged(const std::span<const UUID> assets, const std::span<const fs::path> files)
    {
        std::vector<UUID> targets;
        const auto add = [&](const UUID handle)
        {
            if (!std::ranges::contains(targets, handle))
                targets.push_back(handle);
        };

        for (const UUID handle : assets)
        {
            if (s_Assets.contains(handle) || s_Materials.contains(handle) ||
                s_Shaders.contains(handle) || s_EnvironmentMaps.contains(handle))
                add(handle);
        }

        for (const auto& [handle, shader] : s_Shaders)
        {
            const bool affected = std::ranges::any_of(shader->GetIncludes(), [&](const fs::path& include)
            {
                return std::ranges::contains(files, include);
            });

            if (affected)
                add(handle);
        }

        for (const UUID handle : targets)
        {
            AssetMetadata metadata;
            if (AssetRegistry::TryGetMetadata(handle, metadata))
                CORE_INFO("Hot reload: '{}'", ToGenericUtf8(metadata.Path));

            Reload(handle);
        }
    }

    void AssetManager::Update()
    {
        FinishFontLoads();

        for (auto it = s_Pending.begin(); it != s_Pending.end();)
        {
            if (it->second.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            {
                ++it;
                continue;
            }

            TextureAsset& asset = *s_Assets.at(it->first);
            DecodedTexture decoded = it->second.get();
            it = s_Pending.erase(it);

            try
            {
                if (!decoded.Error.empty())
                    throw Error(decoded.Error);

                const DecodedImage& image = decoded.Image;
                asset.m_Texture = Texture2D::Create(image.Width, image.Height, image.Pixels, decoded.Settings);
                asset.m_State = AssetLoadState::Loaded;
            } catch (const std::exception& e)
            {
                CORE_ERROR("AssetManager: failed to load texture {}: {}",
                           static_cast<u64>(asset.GetHandle()), e.what());

                if (asset.m_State != AssetLoadState::Loaded)
                    asset.m_State = AssetLoadState::Failed;
            }
        }

        for (auto it = s_PendingEnvironments.begin(); it != s_PendingEnvironments.end();)
        {
            if (it->second.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            {
                ++it;
                continue;
            }

            EnvironmentMapAsset& asset = *s_EnvironmentMaps.at(it->first);
            DecodedEnvironment decoded = it->second.get();
            it = s_PendingEnvironments.erase(it);

            try
            {
                if (!decoded.Error.empty())
                    throw Error(decoded.Error);

                const EnvironmentImage& image = decoded.Image;
                asset.m_Texture = Texture2D::Create(image.Width, image.Height, ToHalfPixels(image), {
                    .Format       = ImageFormat::RGBA16F,
                    .Filter       = TextureFilter::Linear,
                    .Wrap         = TextureWrap::Repeat,
                    .GenerateMips = true
                });
                asset.m_Probe = std::move(decoded.Probe);
                asset.m_SourceSize = decoded.SourceSize;
                asset.m_State = AssetLoadState::Loaded;
            } catch (const std::exception& e)
            {
                CORE_ERROR("AssetManager: failed to load environment map {}: {}",
                           static_cast<u64>(asset.GetHandle()), e.what());

                if (asset.m_State != AssetLoadState::Loaded)
                    asset.m_State = AssetLoadState::Failed;
            }

            ++asset.m_Revision;
        }

        for (auto it = s_PendingModels.begin(); it != s_PendingModels.end();)
        {
            if (it->second.Data.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            {
                ++it;
                continue;
            }

            const UUID handle = it->first;
            PendingModel pending = std::move(it->second);
            it = s_PendingModels.erase(it);
            StoreModel(handle, pending.Metadata, pending.Data.get());
        }
    }

    void AssetManager::Clear()
    {
        s_Pending.clear();
        s_Assets.clear();
        s_Sprites.clear();
        s_PhysicsMaterials2D.clear();
        s_PhysicsMaterials3D.clear();
        s_AnimationClips.clear();
        s_AnimatorControllers.clear();
        s_InputActions.clear();
        s_Materials.clear();
        s_Shaders.clear();
        s_DefaultSpriteMaterial.reset();
        s_DefaultMeshMaterial.reset();
        s_Tilesets.clear();
        s_PendingFonts.clear();
        s_Fonts.clear();
        s_Meshes.clear();
        s_MeshMaterials.clear();
        s_PendingModels.clear();
        s_Models.clear();
        s_PendingEnvironments.clear();
        s_EnvironmentMaps.clear();
        s_BlackTexture.reset();
        s_Fallback.reset();
        Prefab::Clear();
    }

    void AssetManager::SetFontCacheDirectory(const fs::path& directory) { s_FontCacheDirectory = directory; }

    fs::path AssetManager::GetFontCacheFile(const UUID handle)
    {
        if (s_FontCacheDirectory.empty() || !handle.IsSet())
            return {};

        return s_FontCacheDirectory / std::format("{:016x}{}", static_cast<u64>(handle), FontAtlasExtension);
    }
}
