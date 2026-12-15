#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Prefab.h"
#include "Assets/AssetStores.h"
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
    std::vector<Scope<AssetStore>>& AssetStores::Stores()
    {
        static std::vector<Scope<AssetStore>> stores;
        return stores;
    }

    using AssetStores::Async;
    using AssetStores::Documents;
    using AssetStores::Models;
    using AssetStores::ForEachStore;

    namespace
    {
        std::unordered_map<UUID, Ref<Sprite>> s_Sprites;
        std::unordered_map<UUID, Ref<ShaderAsset>> s_Shaders;
        Ref<MaterialAsset> s_DefaultSpriteMaterial;
        Ref<MaterialAsset> s_DefaultMeshMaterial;
        fs::path s_FontCacheDirectory;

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

            auto missing = AsyncAssetTraits<TextureAsset>::CreatePlaceholder(UUID(0));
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

#define BYTEFORGE_INSTANTIATE_DOCUMENT_ASSET(TAsset)                                   \
    template BYTEFORGE_API Ref<TAsset> AssetManager::Load<TAsset>(UUID);               \
    template BYTEFORGE_API void AssetManager::Set<TAsset>(UUID, TAsset::DataType);     \
    template BYTEFORGE_API bool AssetManager::Save<TAsset>(UUID);                      \
    template BYTEFORGE_API Result<UUID> AssetManager::Create<TAsset>(const fs::path&);

    BYTEFORGE_DOCUMENT_ASSETS(BYTEFORGE_INSTANTIATE_DOCUMENT_ASSET)

#undef BYTEFORGE_INSTANTIATE_DOCUMENT_ASSET

    Ref<FontAsset> AssetManager::LoadFont(const UUID handle) { return Async<FontAsset>().Load(handle); }

    Ref<const ModelData> AssetManager::LoadModel(const UUID handle) { return Models().Load(handle); }
    void AssetManager::PrefetchModel(const UUID handle) { Models().Prefetch(handle); }
    bool AssetManager::IsModelLoaded(const UUID handle) { return Models().IsLoaded(handle); }
    Ref<Mesh> AssetManager::LoadMesh(const UUID handle) { return Models().LoadMesh(handle); }
    Ref<const ModelMeshData> AssetManager::LoadMeshData(const UUID handle) { return Models().LoadMeshData(handle); }
    std::span<const UUID> AssetManager::GetMeshMaterials(const UUID mesh) { return Models().GetMeshMaterials(mesh); }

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
    }

    void AssetManager::Clear()
    {
        s_Sprites.clear();
        ForEachStore([](AssetStore& store) { store.Clear(); });
        s_Shaders.clear();
        s_DefaultSpriteMaterial.reset();
        s_DefaultMeshMaterial.reset();
        ReleasePlaceholderTextures();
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
