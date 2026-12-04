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

#include <nlohmann/json.hpp>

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

        std::unordered_map<UUID, Ref<TextureAsset>> s_Assets;
        std::unordered_map<UUID, Ref<Sprite>> s_Sprites;
        std::unordered_map<UUID, std::future<DecodedTexture>> s_Pending;
        std::unordered_map<UUID, Ref<PhysicsMaterialAsset>> s_PhysicsMaterials;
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
        std::unordered_map<UUID, Ref<Mesh>> s_Meshes;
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

        void RequestLoad(const UUID handle, const AssetMetadata& metadata)
        {
            const TextureAssetSettings* stored = metadata.GetSettings<TextureAssetSettings>();
            const TextureSettings settings = stored != nullptr ? GetLoadSettings(*stored) : TextureSettings{};
            const fs::path path = metadata.Path;
            AssetSource source = AssetRegistry::GetSource();

            s_Pending.insert_or_assign(handle, JobSystem::Submit([path, settings, source = std::move(source)]
            {
                DecodedTexture result{ .Settings = settings };

                Result<std::vector<std::byte>> encoded = source.Read(path);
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

        Result<PhysicsMaterial2D> ReadPhysicsMaterial(const UUID handle)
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

        Result<> WritePhysicsMaterial(const fs::path& path, const PhysicsMaterial2D material)
        {
            const nlohmann::json data{
                { "friction",   material.Friction   },
                { "bounciness", material.Bounciness }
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

        ModelData data;
        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Model)
            CORE_WARN("AssetManager: model {} is missing", static_cast<u64>(handle));
        else if (Result<ModelData> parsed = ReadModel(metadata))
            data = std::move(*parsed);
        else
            CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), parsed.error());

        auto model = MakeRef<const ModelData>(std::move(data));
        s_Models.emplace(handle, model);
        return model;
    }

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

    Ref<PhysicsMaterialAsset> AssetManager::LoadPhysicsMaterial(const UUID handle)
    {
        if (const auto it = s_PhysicsMaterials.find(handle); it != s_PhysicsMaterials.end())
            return it->second;

        auto asset = MakeRef<PhysicsMaterialAsset>(handle, PhysicsMaterial2D{});
        s_PhysicsMaterials.emplace(handle, asset);

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::PhysicsMaterial2D)
        {
            CORE_ERROR("AssetManager: {} is not a known physics material", static_cast<u64>(handle));
            return asset;
        }

        if (auto material = ReadPhysicsMaterial(handle))
            asset->m_Material = *material;
        else
            CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), material.error());

        return asset;
    }

    void AssetManager::SetPhysicsMaterial(const UUID handle, const PhysicsMaterial2D& material)
    {
        LoadPhysicsMaterial(handle)->m_Material = material;
    }

    bool AssetManager::SavePhysicsMaterial(const UUID handle)
    {
        const auto it = s_PhysicsMaterials.find(handle);
        AssetMetadata metadata;
        if (it == s_PhysicsMaterials.end() || !AssetRegistry::TryGetMetadata(handle, metadata))
            return false;

        const fs::path path = AssetRegistry::GetAssetRoot() / metadata.Path;
        if (const auto written = WritePhysicsMaterial(path, it->second->m_Material); !written)
        {
            CORE_ERROR("AssetManager: cannot save '{}': {}", ToGenericUtf8(metadata.Path), written.error());
            return false;
        }

        return true;
    }

    Result<UUID> AssetManager::CreatePhysicsMaterial(const fs::path& relativePath)
    {
        const fs::path path = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        if (fs::exists(path, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(relativePath));

        if (const auto written = WritePhysicsMaterial(path, PhysicsMaterial2D{}); !written)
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
            s_Models.erase(handle);
            for (const UUID mesh : AssetRegistry::GetSubAssets(handle))
                s_Meshes.erase(mesh);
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

        if (const auto it = s_PhysicsMaterials.find(handle); it != s_PhysicsMaterials.end())
        {
            if (auto material = ReadPhysicsMaterial(handle))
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
            if (s_Assets.contains(handle) || s_Materials.contains(handle) || s_Shaders.contains(handle))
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
    }

    void AssetManager::Clear()
    {
        s_Pending.clear();
        s_Assets.clear();
        s_Sprites.clear();
        s_PhysicsMaterials.clear();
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
        s_Models.clear();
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
