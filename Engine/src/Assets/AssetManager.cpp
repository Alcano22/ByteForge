#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Prefab.h"
#include "Assets/DocumentStore.h"
#include "Assets/AsyncStore.h"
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
        struct PendingModel
        {
            AssetMetadata Metadata;
            std::future<Result<ModelData>> Data;
        };

        std::unordered_map<UUID, Ref<Sprite>> s_Sprites;
        std::unordered_map<UUID, Ref<ShaderAsset>> s_Shaders;
        Ref<MaterialAsset> s_DefaultSpriteMaterial;
        Ref<MaterialAsset> s_DefaultMeshMaterial;
        std::unordered_map<UUID, Ref<const ModelData>> s_Models;
        std::unordered_map<UUID, PendingModel> s_PendingModels;
        std::unordered_map<UUID, Ref<Mesh>> s_Meshes;
        std::unordered_map<UUID, std::vector<UUID>> s_MeshMaterials;
        u64 s_MeshMaterialsRevision = 0;
        Ref<Texture2D> s_BlackTexture;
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

        std::vector<Scope<AssetStore>>& Stores()
        {
            static std::vector<Scope<AssetStore>> stores;
            return stores;
        }

        template<typename TStore>
        TStore& StoreOf()
        {
            static TStore& store = []() -> TStore&
            {
                auto created = MakeScope<TStore>();
                TStore& result = *created;
                Stores().push_back(std::move(created));
                return result;
            }();
            return store;
        }

        template<typename TAsset>
        DocumentStore<TAsset>& Documents() { return StoreOf<DocumentStore<TAsset>>(); }

        template<typename TAsset>
        AsyncStore<TAsset>& Async() { return StoreOf<AsyncStore<TAsset>>(); }

        template<typename Fn>
        void ForEachStore(Fn&& fn)
        {
            std::vector<Scope<AssetStore>>& stores = Stores();
            const usize count = stores.size();
            for (usize i = 0; i < count; ++i)
                fn(*stores[i]);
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

    template<>
    struct AsyncAssetTraits<TextureAsset>
    {
        struct Decoded
        {
            DecodedImage Image;
            TextureSettings Settings;
        };

        static constexpr std::string_view Name = "texture";

        [[nodiscard]] static Ref<TextureAsset> CreatePlaceholder(const UUID handle)
        {
            return MakeRef<TextureAsset>(handle, Fallback());
        }

        [[nodiscard]] static Result<AsyncJob<Decoded>> PrepareJob(const UUID handle)
        {
            AssetMetadata metadata;
            if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Texture2D)
                return Unexpected("{} is not a known texture asset", static_cast<u64>(handle));

            const TextureAssetSettings* stored = metadata.GetSettings<TextureAssetSettings>();
            const TextureSettings settings = stored != nullptr ? GetLoadSettings(*stored) : TextureSettings{};
            const std::optional<usize> modelImage = metadata.IsSubAsset() ? std::optional(metadata.SubIndex)
                                                                          : std::nullopt;

            return [path = metadata.Path, settings, modelImage, source = AssetRegistry::GetSource()]()
                -> Result<Decoded>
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

        static void Finish(TextureAsset& asset, Decoded decoded)
        {
            const DecodedImage& image = decoded.Image;
            asset.m_Texture = Texture2D::Create(image.Width, image.Height, image.Pixels, decoded.Settings);
        }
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

        [[nodiscard]] static Ref<EnvironmentMapAsset> CreatePlaceholder(const UUID handle)
        {
            return MakeRef<EnvironmentMapAsset>(handle, BlackTexture());
        }

        [[nodiscard]] static Result<AsyncJob<Decoded>> PrepareJob(const UUID handle)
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

        static void Finish(EnvironmentMapAsset& asset, Decoded decoded)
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

        static void OnSettled(EnvironmentMapAsset& asset) { ++asset.m_Revision; }
    };

    template<>
    struct AsyncAssetTraits<FontAsset>
    {
        using Decoded = FontAtlasData;

        static constexpr std::string_view Name = "font";

        [[nodiscard]] static Ref<FontAsset> CreatePlaceholder(const UUID handle)
        {
            return MakeRef<FontAsset>(handle);
        }

        [[nodiscard]] static Result<AsyncJob<Decoded>> PrepareJob(const UUID handle)
        {
            if (AssetRegistry::IsPacked())
            {
                std::string entry = AssetRegistry::FontAtlasEntry(handle);
                if (AssetRegistry::ContainsFile(entry))
                {
                    return [entry = std::move(entry), source = AssetRegistry::GetSource()]() -> Result<Decoded>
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
                return [path = GetBuiltInFontPath()]() -> Result<Decoded>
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
                    cached = AssetManager::GetFontCacheFile(handle)]() -> Result<Decoded>
            {
                const Result<std::vector<std::byte>> file = source.Read(path);
                if (!file)
                    return Unexpected(file.error());
                return LoadOrBuildFontAtlas(*file, cached, StoredFontAtlas::Cache);
            };
        }

        static void Finish(FontAsset& asset, Decoded decoded)
        {
            asset.m_Font = MakeRef<Font>(std::move(decoded));
        }
    };

    MaterialData DocumentAssetTraits<MaterialAsset>::ReadSubAsset(const AssetMetadata& metadata)
    {
        return ReadModelMaterial(metadata);
    }

    Ref<TextureAsset> AssetManager::LoadTexture2D(const UUID handle) { return Async<TextureAsset>().Load(handle); }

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

    template<DocumentAssetType TAsset>
    Ref<TAsset> AssetManager::Load(const UUID handle)
    {
        return Documents<TAsset>().Load(handle);
    }

    template<DocumentAssetType TAsset>
    void AssetManager::Set(const UUID handle, typename TAsset::DataType data)
    {
        Documents<TAsset>().Set(handle, std::move(data));
    }

    template<DocumentAssetType TAsset>
    bool AssetManager::Save(const UUID handle)
    {
        return Documents<TAsset>().Save(handle);
    }

    template<DocumentAssetType TAsset>
    Result<UUID> AssetManager::Create(const fs::path& relativePath)
    {
        return DocumentStore<TAsset>::Create(relativePath);
    }

#define BYTEFORGE_INSTANTIATE_DOCUMENT_ASSET(TAsset)                     \
    template Ref<TAsset> AssetManager::Load<TAsset>(UUID);               \
    template void AssetManager::Set<TAsset>(UUID, TAsset::DataType);     \
    template bool AssetManager::Save<TAsset>(UUID);                      \
    template Result<UUID> AssetManager::Create<TAsset>(const fs::path&);

    BYTEFORGE_DOCUMENT_ASSETS(BYTEFORGE_INSTANTIATE_DOCUMENT_ASSET)

#undef BYTEFORGE_INSTANTIATE_DOCUMENT_ASSET

    Ref<FontAsset> AssetManager::LoadFont(const UUID handle) { return Async<FontAsset>().Load(handle); }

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

    Ref<EnvironmentMapAsset> AssetManager::LoadEnvironmentMap(const UUID handle) { return Async<EnvironmentMapAsset>().Load(handle); }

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

    const Ref<MaterialAsset>& AssetManager::GetDefaultMaterial(const ShaderDomain domain)
    {
        const bool mesh = domain == ShaderDomain::Mesh;
        Ref<MaterialAsset>& material = mesh ? s_DefaultMeshMaterial : s_DefaultSpriteMaterial;

        if (!material)
        {
            material = MakeRef<MaterialAsset>(UUID(0), MaterialData{
                .Shader = mesh ? MeshStandardShaderId : SpriteUnlitShaderId
            });
            material->ResolveDependencies();
        }
        return material;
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

                Documents<MaterialAsset>().Reload(child, childMetadata);

                Async<TextureAsset>().Reload(child, childMetadata);
            }
            return;
        }

        for (const auto& [spriteHandle, sprite] : s_Sprites)
        {
            if (sprite->GetTextureAsset()->GetHandle() == handle)
                RefreshSprite(*sprite);
        }

        ForEachStore([&](AssetStore& store) { store.Reload(handle, metadata); });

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
            if (Async<TextureAsset>().Contains(handle) || Documents<MaterialAsset>().Contains(handle) ||
                s_Shaders.contains(handle) || Async<EnvironmentMapAsset>().Contains(handle))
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
        ForEachStore([](AssetStore& store) { store.Update(); });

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
        s_Sprites.clear();
        ForEachStore([](AssetStore& store) { store.Clear(); });
        s_Shaders.clear();
        s_DefaultSpriteMaterial.reset();
        s_DefaultMeshMaterial.reset();
        s_Meshes.clear();
        s_MeshMaterials.clear();
        s_PendingModels.clear();
        s_Models.clear();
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
