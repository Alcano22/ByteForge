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
#include "Engine/Assets/Model.h"
#include "Engine/Assets/ShaderAsset.h"
#include "Engine/Assets/EnvironmentMapAsset.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Renderer/Mesh.h"

#include <expected>
#include <filesystem>
#include <span>
#include <string>

namespace ByteForge
{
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

        [[nodiscard]] static Ref<PhysicsMaterial2DAsset> LoadPhysicsMaterial2D(UUID handle);
        static void SetPhysicsMaterial2D(UUID handle, const PhysicsMaterial2D& material);
        static bool SavePhysicsMaterial2D(UUID handle);
        [[nodiscard]] static Result<UUID> CreatePhysicsMaterial2D(const fs::path& relativePath);

        [[nodiscard]] static Ref<PhysicsMaterial3DAsset> LoadPhysicsMaterial3D(UUID handle);
        static void SetPhysicsMaterial3D(UUID handle, const PhysicsMaterial3D& material);
        static bool SavePhysicsMaterial3D(UUID handle);
        [[nodiscard]] static Result<UUID> CreatePhysicsMaterial3D(const fs::path& relativePath);

        [[nodiscard]] static Result<UUID> CreateScriptGraph(const fs::path& relativePath);

        [[nodiscard]] static Ref<AnimationClipAsset> LoadAnimationClip(UUID handle);

        static void SetAnimationClip(UUID handle, AnimationClipData clip);
        static bool SaveAnimationClip(UUID handle);

        [[nodiscard]] static Result<UUID> CreateAnimationClip(const fs::path& relativePath);

        [[nodiscard]] static Ref<AnimatorControllerAsset> LoadAnimatorController(UUID handle);

        static void SetAnimatorController(UUID handle, AnimatorControllerData controller);
        static bool SaveAnimatorController(UUID handle);

        [[nodiscard]] static Result<UUID> CreateAnimatorController(const fs::path& relativePath);

        [[nodiscard]] static Ref<InputActionsAsset> LoadInputActions(UUID handle);

        static void SetInputActions(UUID handle, InputActionsData data);
        static bool SaveInputActions(UUID handle);

        [[nodiscard]] static Result<UUID> CreateInputActions(const fs::path& relativePath);

        [[nodiscard]] static Ref<MaterialAsset> LoadMaterial(UUID handle);

        static void SetMaterial(UUID handle, MaterialData data);
        static bool SaveMaterial(UUID handle);

        [[nodiscard]] static Result<UUID> CreateMaterial(const fs::path& relativePath);

        [[nodiscard]] static const Ref<MaterialAsset>& GetDefaultMaterial(ShaderDomain domain);

        [[nodiscard]] static Ref<ShaderAsset> LoadShader(UUID handle);
        [[nodiscard]] static Result<UUID> CreateShader(const fs::path& relativePath, ShaderDomain domain);

        [[nodiscard]] static Ref<TilesetAsset> LoadTileset(UUID handle);

        static void SetTileset(UUID handle, TilesetData data);
        static bool SaveTileset(UUID handle);

        [[nodiscard]] static Result<UUID> CreateTileset(const fs::path& relativePath);

        [[nodiscard]] static Result<UUID> CreateScene(const fs::path& relativePath);

        [[nodiscard]] static Ref<FontAsset> LoadFont(UUID handle);

        [[nodiscard]] static Ref<const ModelData> LoadModel(UUID handle);
        static void PrefetchModel(UUID handle);
        [[nodiscard]] static bool IsModelLoaded(UUID handle);
        [[nodiscard]] static Ref<Mesh> LoadMesh(UUID handle);
        [[nodiscard]] static Ref<const ModelMeshData> LoadMeshData(UUID handle);

        [[nodiscard]] static std::span<const UUID> GetMeshMaterials(UUID mesh);
        [[nodiscard]] static Result<usize> ExtractModelMaterials(UUID model);
        [[nodiscard]] static Result<usize> ExtractModelTextures(UUID model);

        [[nodiscard]] static Ref<EnvironmentMapAsset> LoadEnvironmentMap(UUID handle);

        static void Reload(UUID handle);
        static void ReloadChanged(std::span<const UUID> assets, std::span<const fs::path> files);

    private:
        static void RequestFontLoad(UUID handle);
        static void FinishFontLoads();

        static void RefreshSprite(Sprite& sprite);

        static void ResolveMaterial(MaterialAsset& material);
    };
}
