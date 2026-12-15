#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Pak.h"
#include "Engine/Assets/Model.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/Platform.h"

#include <nlohmann/json.hpp>
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <format>
#include <span>
#include <system_error>

namespace ByteForge
{
    namespace
    {
        bool IsTemporaryFile(const fs::path& path) { return path.extension() == TemporaryFileExtension; }

        bool IsInside(const fs::path& path, const fs::path& directory)
        {
            const auto [directoryIt, pathIt] = std::mismatch(directory.begin(), directory.end(),
                                                             path.begin(), path.end());
            return directoryIt == directory.end() && pathIt != path.end();
        }

        fs::path GetMetaPath(const fs::path& absolutePath)
        {
            fs::path metaPath = absolutePath;
            metaPath += AssetRegistry::MetaExtension;
            return metaPath;
        }

        bool ParseMeta(const nlohmann::json& data, AssetMetadata& outMetadata)
        {
            if (!data.is_object() || !data.contains("uuid") || !data.contains("type"))
                return false;

            try
            {
                outMetadata.Handle = UUID(data.at("uuid").get<u64>());
                outMetadata.Type = AssetTypeFromString(data.at("type").get<std::string>());
                outMetadata.Settings = DeserializeAssetSettings(outMetadata.Type,
                                                                data.value("settings", nlohmann::json::object()));
                return true;
            } catch (const nlohmann::json::exception&)
            {
                return false;
            }
        }

        bool ParseMetaBytes(const std::span<const std::byte> bytes, const std::string_view source,
                            AssetMetadata& outMetadata)
        {
            const Result<nlohmann::json> json = ParseJson(bytes, source);
            return json && ParseMeta(*json, outMetadata);
        }

        bool IsEngineData(const fs::path& path)
        {
            return !path.empty() && ToUtf8(*path.begin()).starts_with('.');
        }
    }

    // AssetSource

    Result<std::vector<std::byte> > AssetSource::Read(const fs::path& relativePath) const
    {
        if (m_Archive)
            return m_Archive->Read(ToGenericUtf8(relativePath));

        return ReadBinaryFile(m_Root / relativePath);
    }

    // AssetRegistry

    fs::path AssetRegistry::s_AssetRoot;
    std::unordered_map<UUID, AssetMetadata> AssetRegistry::s_Assets;
    std::unordered_map<std::string, UUID> AssetRegistry::s_PathToHandle;
    std::unordered_map<UUID, std::vector<UUID>> AssetRegistry::s_SubAssets;
    Ref<PakArchive> AssetRegistry::s_Archive;

    u64 AssetRegistry::s_Revision = 0;

    void AssetRegistry::Init(const fs::path& assetRoot)
    {
        Clear();
        s_AssetRoot = assetRoot;

        if (!fs::exists(s_AssetRoot))
        {
            CORE_WARN("AssetRegistry::Init: asset root '{}' does not exist", ToUtf8(s_AssetRoot));
            return;
        }

        for (const auto& entry : fs::recursive_directory_iterator(s_AssetRoot))
        {
            if (!entry.is_regular_file() || IsMetaFile(entry.path()) || IsTemporaryFile(entry.path())) continue;

            Import(fs::relative(entry.path(), s_AssetRoot));
        }

        CORE_DEBUG("AssetRegistry: indexed {} asset(s) under '{}'", s_Assets.size(), ToUtf8(s_AssetRoot));
    }

    Result<> AssetRegistry::Mount(const fs::path& archive)
    {
        Clear();

        Result<Scope<PakArchive>> opened = PakArchive::Open(archive);
        if (!opened)
            return Unexpected(opened.error());

        s_AssetRoot = "assets";
        s_Archive = std::move(*opened);

        usize skipped = 0;
        for (const PakEntry& entry : s_Archive->GetEntries())
        {
            const fs::path path = PathFromUtf8(entry.Path);
            if (IsMetaFile(path) || IsEngineData(path)) continue;

            const Result<std::vector<std::byte>> meta = s_Archive->Read(entry.Path + MetaExtension);

            AssetMetadata metadata;
            if (!meta || !ParseMetaBytes(*meta, entry.Path, metadata))
            {
                CORE_WARN("AssetRegistry: '{}' has no valid metadata in the archive and is skipped", entry.Path);
                ++skipped;
                continue;
            }

            metadata.Path = path;
            s_PathToHandle[entry.Path] = metadata.Handle;
            RegisterSubAssets(metadata);
            s_Assets[metadata.Handle] = std::move(metadata);
        }

        ++s_Revision;

        CORE_DEBUG("AssetRegistry: mounted {} asset(s) from '{}'{}", s_Assets.size(), ToGenericUtf8(archive),
                   skipped > 0 ? std::format(" ({} skipped)", skipped) : std::string());
        return {};
    }

    UUID AssetRegistry::Import(const fs::path& relativePath)
    {
        const std::string key = ToGenericUtf8(relativePath);

        if (const auto it = s_PathToHandle.find(key); it != s_PathToHandle.end())
            return it->second;

        if (IsPacked())
        {
            CORE_ERROR("AssetRegistry: '{}' is not in the archive", key);
            return UUID(0);
        }

        const fs::path absolutePath = s_AssetRoot / relativePath;
        const fs::path metaPath = GetMetaPath(absolutePath);

        AssetMetadata metadata;
        if (!ReadMeta(metaPath, metadata))
        {
            metadata.Handle = UUID();
            metadata.Type = AssetTypeFromExtension(ToUtf8(absolutePath.extension()));
            metadata.Path = relativePath;
            metadata.Settings = DefaultAssetSettings(metadata.Type);
            WriteMeta(absolutePath, metadata);
        } else
        {
            metadata.Path = relativePath;

            if (metadata.Type == AssetType::None)
            {
                const AssetType detected = AssetTypeFromExtension(ToUtf8(absolutePath.extension()));
                if (detected != AssetType::None)
                {
                    metadata.Type = detected;
                    metadata.Settings = DefaultAssetSettings(detected);
                    WriteMeta(absolutePath, metadata);
                }
            }
        }

        s_Assets[metadata.Handle] = metadata;
        s_PathToHandle[key] = metadata.Handle;
        RegisterSubAssets(metadata);
        ++s_Revision;
        return metadata.Handle;
    }

    Result<> AssetRegistry::Move(const fs::path& from, const fs::path& to)
    {
        if (IsPacked())
            return Unexpected("the assets are packed and read-only");

        const fs::path fromNormal = from.lexically_normal();
        const fs::path toNormal = to.lexically_normal();

        const fs::path source = s_AssetRoot / fromNormal;
        const fs::path target = s_AssetRoot / toNormal;

        std::error_code error;
        if (!fs::exists(source, error))
            return Unexpected("it does not exist");

        if (fs::exists(target, error) && !fs::equivalent(source, target, error))
            return Unexpected("'{}' already exists", ToGenericUtf8(toNormal));

        const bool isDirectory = fs::is_directory(source, error);

        fs::rename(source, target, error);
        if (error)
            return Unexpected(error.message());

        if (!isDirectory && fs::exists(GetMetaPath(source), error))
        {
            fs::rename(GetMetaPath(source), GetMetaPath(target), error);
            if (error)
            {
                std::error_code rollbackError;
                fs::rename(target, source, rollbackError);
                return Unexpected("Could not move the metadata: {}", error.message());
            }
        }

        for (auto& [handle, metadata] : s_Assets)
        {
            fs::path newPath;
            if (metadata.Path == fromNormal)
                newPath = toNormal;
            else if (isDirectory && IsInside(metadata.Path, fromNormal))
                newPath = toNormal / metadata.Path.lexically_relative(fromNormal);
            else
                continue;

            if (!metadata.IsSubAsset())
            {
                s_PathToHandle.erase(ToGenericUtf8(metadata.Path));
                s_PathToHandle[ToGenericUtf8(newPath)] = handle;
            }
            metadata.Path = std::move(newPath);
        }

        ++s_Revision;
        return {};
    }

    Result<> AssetRegistry::MoveToTrash(const fs::path& relativePath)
    {
        if (IsPacked())
            return Unexpected("the assets are packed and read-only");

        const fs::path normal = relativePath.lexically_normal();
        if (normal.empty() || normal == ".")
            return Unexpected("the asset root cannot be deleted");

        const fs::path absolute = s_AssetRoot / normal;

        std::error_code error;
        const bool isDirectory = fs::is_directory(absolute, error);

        if (Result<> trashed = Platform::MoveToTrash(absolute); !trashed)
            return trashed;

        if (const fs::path metaPath = GetMetaPath(absolute); !isDirectory && fs::exists(metaPath, error))
        {
            if (const Result<> trashedMeta = Platform::MoveToTrash(metaPath); !trashedMeta)
                CORE_WARN("AssetRegistry: '{}' stays next to the deleted asset: {}",
                          ToGenericUtf8(metaPath.filename()), trashedMeta.error());
        }

        std::erase_if(s_Assets, [&](const auto& pair)
        {
            const fs::path& path = pair.second.Path;
            if (path != normal && !(isDirectory && IsInside(path, normal)))
                return false;

            s_PathToHandle.erase(ToGenericUtf8(path));
            s_SubAssets.erase(pair.first);
            return true;
        });

        ++s_Revision;
        return {};
    }

    AssetSyncResult AssetRegistry::Synchronize(const FileChanges& changes)
    {
        AssetSyncResult result;
        if (IsPacked() || changes.IsEmpty())
            return result;

        std::vector<std::pair<UUID, FileChange>> vanished;
        for (const FileChange& change : changes.Removed)
        {
            const auto it = s_PathToHandle.find(ToGenericUtf8(change.Path));
            if (it == s_PathToHandle.end()) continue;

            const auto asset = s_Assets.find(it->second);
            if (asset == s_Assets.end() || asset->second.Path != change.Path)
            {
                s_PathToHandle.erase(it);
                continue;
            }

            vanished.emplace_back(it->second, change);
        }

        const auto relocate = [&](const auto vanishedIt, const fs::path& to)
        {
            Relocate(vanishedIt->first, to);
            result.Moved.push_back(vanishedIt->first);
            vanished.erase(vanishedIt);
        };

        for (const FileChange& change : changes.Added)
        {
            if (s_PathToHandle.contains(ToGenericUtf8(change.Path))) continue;

            const fs::path absolute = s_AssetRoot / change.Path;

            AssetMetadata metadata;
            if (ReadMeta(GetMetaPath(absolute), metadata))
            {
                const auto moved = std::ranges::find(vanished, metadata.Handle, &std::pair<UUID, FileChange>::first);
                if (moved != vanished.end())
                {
                    relocate(moved, change.Path);
                    continue;
                }

                if (s_Assets.contains(metadata.Handle))
                {
                    metadata.Handle = UUID();
                    metadata.Path = change.Path;
                    WriteMeta(absolute, metadata);
                    Register(metadata);
                    result.Added.push_back(metadata.Handle);

                    CORE_INFO("AssetRegistry: '{}' is a copy and gets an id of its own", ToGenericUtf8(change.Path));
                    continue;
                }
            } else
            {
                const auto matches = [&](const std::pair<UUID, FileChange>& entry)
                {
                    return entry.second.Stamp == change.Stamp
                        && entry.second.Path.extension() == change.Path.extension();
                };

                if (std::ranges::count_if(vanished, matches) == 1)
                {
                    const auto moved = std::ranges::find_if(vanished, matches);

                    std::error_code error;
                    fs::rename(GetMetaPath(s_AssetRoot / moved->second.Path), GetMetaPath(absolute), error);
                    if (!error)
                    {
                        CORE_INFO("AssetRegistry: '{}' was renamed to '{}', its .meta moved along",
                                  ToGenericUtf8(moved->second.Path), ToGenericUtf8(change.Path));
                        relocate(moved, change.Path);
                        continue;
                    }
                }
            }

            result.Added.push_back(Import(change.Path));
        }

        for (const auto& [handle, change] : vanished)
        {
            Forget(handle);
            result.Removed.push_back(handle);
        }

        for (const FileChange& change : changes.Modified)
        {
            const auto it = s_PathToHandle.find(ToGenericUtf8(change.Path));
            if (it == s_PathToHandle.end()) continue;

            const UUID handle = it->second;

            if (const auto asset = s_Assets.find(handle); asset != s_Assets.end() && asset->second.Type == AssetType::Model)
            {
                const AssetMetadata owner = asset->second;
                UnregisterSubAssets(handle);
                RegisterSubAssets(owner);
            }

            result.Modified.push_back(handle);
        }

        if (!result.IsEmpty())
            ++s_Revision;

        return result;
    }

    bool AssetRegistry::IsWatchedFile(const fs::path& relativePath)
    {
        return !IsMetaFile(relativePath) && !IsTemporaryFile(relativePath);
    }

    bool AssetRegistry::TryGetMetadata(const UUID handle, AssetMetadata& outMetadata)
    {
        const auto it = s_Assets.find(handle);
        if (it == s_Assets.end())
            return false;

        outMetadata = it->second;
        return true;
    }

    UUID AssetRegistry::GetHandle(const fs::path& relativePath)
    {
        const auto it = s_PathToHandle.find(ToGenericUtf8(relativePath));
        return it != s_PathToHandle.end() ? it->second : UUID(0);
    }

    fs::path AssetRegistry::Resolve(const UUID handle)
    {
        AssetMetadata metadata;
        if (!TryGetMetadata(handle, metadata))
            return {};

        return s_AssetRoot / metadata.Path;
    }

    Result<std::vector<std::byte>> AssetRegistry::Read(const UUID handle)
    {
        const auto it = s_Assets.find(handle);
        if (it == s_Assets.end())
            return Unexpected("{} is not a known asset", static_cast<u64>(handle));

        return ReadFile(it->second.Path);
    }

    Result<std::vector<std::byte>> AssetRegistry::ReadFile(const fs::path& relativePath)
    {
        return GetSource().Read(relativePath);
    }

    Result<nlohmann::json> AssetRegistry::ReadJson(const UUID handle)
    {
        const auto it = s_Assets.find(handle);
        if (it == s_Assets.end())
            return Unexpected("{} is not a known asset", static_cast<u64>(handle));

        const Result<std::vector<std::byte>> bytes = ReadFile(it->second.Path);
        if (!bytes)
            return Unexpected(bytes.error());

        return ParseJson(*bytes, ToGenericUtf8(it->second.Path));
    }

    bool AssetRegistry::ContainsFile(const fs::path& relativePath)
    {
        if (s_Archive)
            return s_Archive->Contains(ToGenericUtf8(relativePath));

        std::error_code error;
        return fs::is_regular_file(s_AssetRoot / relativePath, error);
    }

    AssetSource AssetRegistry::GetSource()
    {
        AssetSource source;
        source.m_Root = s_AssetRoot;
        source.m_Archive = s_Archive;
        return source;
    }

    std::vector<AssetMetadata> AssetRegistry::GetAssetsOfType(const AssetType type)
    {
        std::vector<AssetMetadata> result;
        for (const auto& [handle, metadata] : s_Assets)
        {
            if (metadata.Type == type)
                result.push_back(metadata);
        }

        std::ranges::sort(result, [](const AssetMetadata& a, const AssetMetadata& b)
        {
            if (a.Path != b.Path)
                return a.Path < b.Path;
            return a.Name < b.Name;
        });
        return result;
    }

    std::vector<UUID> AssetRegistry::GetSubAssets(const UUID owner)
    {
        const auto it = s_SubAssets.find(owner);
        return it != s_SubAssets.end() ? it->second : std::vector<UUID>{};
    }

    bool AssetRegistry::SetSettings(const UUID handle, AssetSettings settings)
    {
        const auto it = s_Assets.find(handle);
        if (it == s_Assets.end())
            return false;

        if (settings.index() != DefaultAssetSettings(it->second.Type).index())
        {
            CORE_ERROR("AssetRegistry::SetSettings: wrong settings type for '{}'", ToUtf8(it->second.Path));
            return false;
        }

        it->second.Settings = std::move(settings);
        WriteMeta(s_AssetRoot / it->second.Path, it->second);

        const AssetMetadata owner = it->second;
        UnregisterSubAssets(handle);
        RegisterSubAssets(owner);

        ++s_Revision;
        return true;
    }

    void AssetRegistry::MarkModified(const UUID handle)
    {
        if (s_Assets.contains(handle))
            ++s_Revision;
    }

    void AssetRegistry::Clear()
    {
        s_AssetRoot.clear();
        s_Assets.clear();
        s_PathToHandle.clear();
        s_SubAssets.clear();
        s_Archive.reset();
        ++s_Revision;
    }

    void AssetRegistry::WriteMeta(const fs::path& absolutePath, const AssetMetadata& metadata)
    {
        if (IsPacked()) return;

        nlohmann::json data;
        data["uuid"] = static_cast<u64>(metadata.Handle);
        data["type"] = AssetTypeToString(metadata.Type);
        data["settings"] = SerializeAssetSettings(metadata.Settings);

        if (const auto written = WriteJsonFile(GetMetaPath(absolutePath), data); !written)
            CORE_ERROR("AssetRegistry: {}", written.error());
    }

    bool AssetRegistry::ReadMeta(const fs::path& metaPath, AssetMetadata& outMetadata)
    {
        std::error_code error;
        if (!fs::exists(metaPath, error))
            return false;

        const Result<nlohmann::json> data = ReadJsonFile(metaPath);
        if (!data)
        {
            CORE_ERROR("AssetRegistry: {}", data.error());
            return false;
        }

        return ParseMeta(*data, outMetadata);
    }

    void AssetRegistry::Register(const AssetMetadata& metadata)
    {
        s_Assets[metadata.Handle] = metadata;
        s_PathToHandle[ToGenericUtf8(metadata.Path)] = metadata.Handle;
        RegisterSubAssets(metadata);
        ++s_Revision;
    }

    void AssetRegistry::Forget(const UUID handle)
    {
        const auto it = s_Assets.find(handle);
        if (it == s_Assets.end()) return;

        s_PathToHandle.erase(ToGenericUtf8(it->second.Path));
        UnregisterSubAssets(handle);
        s_Assets.erase(handle);
        ++s_Revision;
    }

    void AssetRegistry::Relocate(const UUID handle, const fs::path& to)
    {
        const auto it = s_Assets.find(handle);
        if (it == s_Assets.end()) return;

        s_PathToHandle.erase(ToGenericUtf8(it->second.Path));
        s_PathToHandle[ToGenericUtf8(to)] = handle;
        it->second.Path = to;

        for (const UUID child : GetSubAssets(handle))
        {
            if (const auto sub = s_Assets.find(child); sub != s_Assets.end())
                sub->second.Path = to;
        }

        ++s_Revision;
    }

    void AssetRegistry::RegisterSubAssets(const AssetMetadata& owner)
    {
        if (owner.Type == AssetType::Model)
        {
            RegisterModelSubAssets(owner);
            return;
        }

        const auto* texture = owner.GetSettings<TextureAssetSettings>();
        if (texture == nullptr) return;

        std::vector<UUID>& children = s_SubAssets[owner.Handle];

        const auto add = [&](const UUID id, std::string name)
        {
            if (!id.IsSet() || s_Assets.contains(id))
            {
                CORE_ERROR("AssetRegistry: sprite {} of '{}' clashes with another asset and is skipped",
                           static_cast<u64>(id), ToGenericUtf8(owner.Path));
                return;
            }

            s_Assets[id] = AssetMetadata{
                .Handle = id,
                .Type   = AssetType::Sprite,
                .Path   = owner.Path,
                .Parent = owner.Handle,
                .Name   = std::move(name)
            };
            children.push_back(id);
        };

        if (texture->Mode == SpriteMode::Single)
            add(GetSingleSpriteId(owner.Handle), {});
        else
        {
            for (const SpriteRegion& region : texture->Sprites)
                add(region.Id, region.Name);
        }
    }

    void AssetRegistry::UnregisterSubAssets(const UUID owner)
    {
        const auto it = s_SubAssets.find(owner);
        if (it == s_SubAssets.end()) return;

        for (const UUID child : it->second)
            s_Assets.erase(child);

        s_SubAssets.erase(it);
    }

    void AssetRegistry::RegisterModelSubAssets(const AssetMetadata& owner)
    {
        const Result<std::vector<std::byte>> file = ReadFile(owner.Path);
        if (!file)
        {
            CORE_WARN("AssetRegistry: cannot read '{}': {}", ToGenericUtf8(owner.Path), file.error());
            return;
        }

        const Result<ModelInfo> info = ReadModelInfo(*file);
        if (!info)
        {
            CORE_WARN("AssetRegistry: '{}' is not a valid glTF file: {}", ToGenericUtf8(owner.Path), info.error());
            return;
        }

        std::vector<UUID>& children = s_SubAssets[owner.Handle];

        const auto add = [&](const UUID id, const AssetType type, const usize index, std::string name,
                             AssetSettings settings)
        {
            if (s_Assets.contains(id))
            {
                CORE_ERROR("AssetRegistry: {} {} of '{}' clashes with another asset and is skipped",
                           magic_enum::enum_name(type), static_cast<u64>(id), ToGenericUtf8(owner.Path));
                return;
            }

            s_Assets[id] = AssetMetadata{
                .Handle   = id,
                .Type     = type,
                .Path     = owner.Path,
                .Settings = std::move(settings),
                .Parent   = owner.Handle,
                .Name     = std::move(name),
                .SubIndex = index
            };
            children.push_back(id);
        };

        for (usize i = 0; i < info->MeshNames.size(); ++i)
            add(GetModelMeshId(owner.Handle, i), AssetType::Mesh, i, info->MeshNames[i], std::monostate{});

        for (usize i = 0; i < info->Materials.size(); ++i)
            add(GetModelMaterialId(owner.Handle, i), AssetType::Material, i, info->Materials[i].Name, std::monostate{});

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
    }
}
