#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/PhysicsMaterial2D.h"
#include "Engine/Assets/PhysicsMaterial3D.h"
#include "Engine/Assets/TextureAsset.h"
#include "Engine/Assets/AnimationClip.h"
#include "Engine/Assets/AnimatorController.h"
#include "Engine/Assets/FontAsset.h"
#include "Engine/Assets/InputActions.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Assets/Sprite.h"
#include "Engine/Assets/Tileset.h"
#include "Engine/Assets/ParticleSystem.h"
#include "Engine/Assets/Model.h"
#include "Engine/Assets/ShaderAsset.h"
#include "Engine/Assets/EnvironmentMapAsset.h"
#include "Engine/Assets/RenderPipeline.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Renderer/Mesh.h"

#include <concepts>
#include <expected>
#include <filesystem>
#include <span>
#include <string>

#define BYTEFORGE_DOCUMENT_ASSETS(X) \
    X(PhysicsMaterial2DAsset)        \
    X(PhysicsMaterial3DAsset)        \
    X(AnimationClipAsset)            \
    X(AnimatorControllerAsset)       \
    X(InputActionsAsset)             \
    X(MaterialAsset)                 \
    X(TilesetAsset)                  \
    X(ParticleSystemAsset)           \
    X(RenderPipelineAsset)

namespace ByteForge
{
#define BYTEFORGE_IS_DOCUMENT_ASSET(TType) std::same_as<TAsset, TType> ||

    template<typename TAsset>
    concept DocumentAssetType = BYTEFORGE_DOCUMENT_ASSETS(BYTEFORGE_IS_DOCUMENT_ASSET) false;

#undef BYTEFORGE_IS_DOCUMENT_ASSET

    class BYTEFORGE_API AssetManager
    {
    public:
        static void Update();
        static void Clear();

        static void SetFontCacheDirectory(const fs::path& directory);
        [[nodiscard]] static fs::path GetFontCacheFile(UUID handle);

        [[nodiscard]] static Ref<TextureAsset> LoadTexture2D(UUID handle);
        [[nodiscard]] static Ref<TextureAsset> LoadTexture2D(const fs::path& relativePath);

        [[nodiscard]] static Ref<Texture2D> GetLoadedTexture2D(UUID handle);

        [[nodiscard]] static Ref<Sprite> LoadSprite(UUID handle);
        static void ReloadSprites(UUID texture);

        template<DocumentAssetType TAsset>
        [[nodiscard]] static Ref<TAsset> Load(UUID handle);

        template<DocumentAssetType TAsset>
        static void Set(UUID handle, typename TAsset::DataType data);

        template<DocumentAssetType TAsset>
        static bool Save(UUID handle);

        template<DocumentAssetType TAsset>
        [[nodiscard]] static Result<UUID> Create(const fs::path& relativePath);

        [[nodiscard]] static Result<UUID> CreateScriptGraph(const fs::path& relativePath);

        [[nodiscard]] static const Ref<MaterialAsset>& GetDefaultMaterial(ShaderDomain domain);

        [[nodiscard]] static Ref<ShaderAsset> LoadShader(UUID handle);
        [[nodiscard]] static Result<UUID> CreateShader(const fs::path& relativePath, ShaderDomain domain);

        [[nodiscard]] static Result<UUID> CreateScene(const fs::path& relativePath);

        [[nodiscard]] static Ref<FontAsset> LoadFont(UUID handle);

        [[nodiscard]] static Ref<const ModelData> LoadModel(UUID handle);
        static void PrefetchModel(UUID handle);
        [[nodiscard]] static bool IsModelLoaded(UUID handle);
        [[nodiscard]] static Ref<Mesh> LoadMesh(UUID handle);
        [[nodiscard]] static Ref<const ModelMeshData> LoadMeshData(UUID handle);

        [[nodiscard]] static std::span<const UUID> GetMeshMaterials(UUID mesh);
        [[nodiscard]] static Result<usize> ExtractModelMaterials(UUID handle);
        [[nodiscard]] static Result<usize> ExtractModelTextures(UUID handle);

        [[nodiscard]] static Ref<EnvironmentMapAsset> LoadEnvironmentMap(UUID handle);

        static void Reload(UUID handle);
        static void ReloadChanged(std::span<const UUID> assets, std::span<const fs::path> files);

    private:
        static void RefreshSprite(Sprite& sprite);
    };

#define BYTEFORGE_DECLARE_DOCUMENT_ASSET(TAsset)                                              \
    extern template BYTEFORGE_API Ref<TAsset> AssetManager::Load<TAsset>(UUID);               \
    extern template BYTEFORGE_API void AssetManager::Set<TAsset>(UUID, TAsset::DataType);     \
    extern template BYTEFORGE_API bool AssetManager::Save<TAsset>(UUID);                      \
    extern template BYTEFORGE_API Result<UUID> AssetManager::Create<TAsset>(const fs::path&);

    BYTEFORGE_DOCUMENT_ASSETS(BYTEFORGE_DECLARE_DOCUMENT_ASSET)

#undef BYTEFORGE_DECLARE_DOCUMENT_ASSET
}
