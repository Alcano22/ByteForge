#include "Assets/SubAssets.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Model.h"
#include "Engine/Assets/SpriteSheet.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/Log.h"

#include <string>
#include <utility>

namespace ByteForge
{
    namespace
    {
        AssetMetadata MakeSubAsset(const AssetMetadata& owner, const UUID id, const AssetType type, std::string name)
        {
            return AssetMetadata{
                .Handle = id,
                .Type   = type,
                .Path   = owner.Path,
                .Parent = owner.Handle,
                .Name   = std::move(name)
            };
        }

        std::vector<AssetMetadata> CollectSprites(const AssetMetadata& owner)
        {
            std::vector<AssetMetadata> result;

            const auto* texture = owner.GetSettings<TextureAssetSettings>();
            if (texture == nullptr)
                return result;

            if (texture->Mode == SpriteMode::Single)
                result.push_back(MakeSubAsset(owner, GetSingleSpriteId(owner.Handle), AssetType::Sprite, {}));
            else
            {
                for (const SpriteRegion& region : texture->Sprites)
                    result.push_back(MakeSubAsset(owner, region.Id, AssetType::Sprite, region.Name));
            }

            return result;
        }

        std::vector<AssetMetadata> CollectModelSubAssets(const AssetMetadata& owner, const AssetSource& source)
        {
            std::vector<AssetMetadata> result;

            const Result<std::vector<std::byte>> file = source.Read(owner.Path);
            if (!file)
            {
                CORE_WARN("AssetRegistry: cannot read '{}': {}", ToGenericUtf8(owner.Path), file.error());
                return result;
            }

            const Result<ModelInfo> info = ReadModelInfo(*file);
            if (!info)
            {
                CORE_WARN("AssetRegistry: '{}' is not a valid glTF file: {}",
                          ToGenericUtf8(owner.Path), info.error());
                return result;
            }

            const auto add = [&](const UUID id, const AssetType type, const usize index, std::string name,
                                 AssetSettings settings)
            {
                AssetMetadata metadata = MakeSubAsset(owner, id, type, std::move(name));
                metadata.Settings = std::move(settings);
                metadata.SubIndex = index;
                result.push_back(std::move(metadata));
            };

            for (usize i = 0; i < info->MeshNames.size(); ++i)
                add(GetModelMeshId(owner.Handle, i), AssetType::Mesh, i, info->MeshNames[i], std::monostate{});

            for (usize i = 0; i < info->Materials.size(); ++i)
                add(GetModelMaterialId(owner.Handle, i), AssetType::Material, i, info->Materials[i].Name,
                    std::monostate{});

            for (usize i = 0; i < info->Images.size(); ++i)
            {
                const ModelImageData& image = info->Images[i];
                if (!image.Uri.empty()) continue;

                if (image.Extension.empty())
                {
                    CORE_WARN("AssetRegistry: image '{}' in '{}' is neither PNG nor JPEG and is skipped",
                              image.Name, ToGenericUtf8(owner.Path));
                    continue;
                }

                add(GetModelTextureId(owner.Handle, i), AssetType::Texture2D, i, image.Name,
                    GetModelTextureSettings(image.Usage));
            }

            return result;
        }
    }

    std::vector<AssetMetadata> CollectSubAssets(const AssetMetadata& owner, const AssetSource& source)
    {
        if (owner.Type == AssetType::Model)
            return CollectModelSubAssets(owner, source);

        return CollectSprites(owner);
    }
}
