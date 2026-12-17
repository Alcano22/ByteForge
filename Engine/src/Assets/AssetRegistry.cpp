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

    std::atomic<AssetRegistry*> AssetRegistry::s_Current = nullptr;

    AssetRegistry::AssetRegistry()
    {
        AssetRegistry* expected = nullptr;
        if (!s_Current.compare_exchange_strong(expected, this))
            throw LogicError("AssetRegistry: another asset registry already exists");
    }

    AssetRegistry::~AssetRegistry() { s_Current.store(nullptr, std::memory_order_release); }

    AssetRegistry& AssetRegistry::Current()
    {
        AssetRegistry* current = s_Current.load(std::memory_order_acquire);
        if (current == nullptr)
            throw LogicError("AssetRegistry: no asset registry exists");

        return *current;
    }

    void AssetRegistry::Init(const fs::path& assetRoot)
    {
        Clear();
        Current().m_AssetRoot = assetRoot;

        if (!fs::exists(Current().m_AssetRoot))
        {
            CORE_WARN("AssetRegistry::Init: asset root '{}' does not exist", ToUtf8(Current().m_AssetRoot));
            return;
        }

        for (const auto& entry : fs::recursive_directory_iterator(Current().m_AssetRoot))
        {
            if (!entry.is_regular_file() || IsMetaFile(entry.path()) || IsTemporaryFile(entry.path())) continue;

            Import(fs::relative(entry.path(), Current().m_AssetRoot));
        }

        CORE_DEBUG("AssetRegistry: indexed {} asset(s) under '{}'", Current().m_Assets.size(), ToUtf8(Current().m_AssetRoot));
    }

    Result<> AssetRegistry::Mount(const fs::path& archive)
    {
        Clear();

        Result<Scope<PakArchive>> opened = PakArchive::Open(archive);
        if (!opened)
            return Unexpected(opened.error());

        Current().m_AssetRoot = "assets";
        Current().m_Archive = std::move(*opened);

        usize skipped = 0;
        for (const PakEntry& entry : Current().m_Archive->GetEntries())
        {
            const fs::path path = PathFromUtf8(entry.Path);
            if (IsMetaFile(path) || IsEngineData(path)) continue;

            const Result<std::vector<std::byte>> meta = Current().m_Archive->Read(entry.Path + MetaExtension);

            AssetMetadata metadata;
            if (!meta || !ParseMetaBytes(*meta, entry.Path, metadata))
            {
                CORE_WARN("AssetRegistry: '{}' has no valid metadata in the archive and is skipped", entry.Path);
                ++skipped;
                continue;
            }

            metadata.Path = path;
            Current().m_PathToHandle[entry.Path] = metadata.Handle;
            RegisterSubAssets(metadata);
            Current().m_Assets[metadata.Handle] = std::move(metadata);
        }

        ++Current().m_Revision;

        CORE_DEBUG("AssetRegistry: mounted {} asset(s) from '{}'{}", Current().m_Assets.size(), ToGenericUtf8(archive),
                   skipped > 0 ? std::format(" ({} skipped)", skipped) : std::string());
        return {};
    }

    UUID AssetRegistry::Import(const fs::path& relativePath)
    {
        const std::string key = ToGenericUtf8(relativePath);

        if (const auto it = Current().m_PathToHandle.find(key); it != Current().m_PathToHandle.end())
            return it->second;

        if (IsPacked())
        {
            CORE_ERROR("AssetRegistry: '{}' is not in the archive", key);
            return UUID(0);
        }

        const fs::path absolutePath = Current().m_AssetRoot / relativePath;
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

        Current().m_Assets[metadata.Handle] = metadata;
        Current().m_PathToHandle[key] = metadata.Handle;
        RegisterSubAssets(metadata);
        ++Current().m_Revision;
        return metadata.Handle;
    }

    Result<> AssetRegistry::Move(const fs::path& from, const fs::path& to)
    {
        if (IsPacked())
            return Unexpected("the assets are packed and read-only");

        const fs::path fromNormal = from.lexically_normal();
        const fs::path toNormal = to.lexically_normal();

        const fs::path source = Current().m_AssetRoot / fromNormal;
        const fs::path target = Current().m_AssetRoot / toNormal;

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

        for (auto& [handle, metadata] : Current().m_Assets)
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
                Current().m_PathToHandle.erase(ToGenericUtf8(metadata.Path));
                Current().m_PathToHandle[ToGenericUtf8(newPath)] = handle;
            }
            metadata.Path = std::move(newPath);
        }

        ++Current().m_Revision;
        return {};
    }

    Result<> AssetRegistry::MoveToTrash(const fs::path& relativePath)
    {
        if (IsPacked())
            return Unexpected("the assets are packed and read-only");

        const fs::path normal = relativePath.lexically_normal();
        if (normal.empty() || normal == ".")
            return Unexpected("the asset root cannot be deleted");

        const fs::path absolute = Current().m_AssetRoot / normal;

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

        std::erase_if(Current().m_Assets, [&](const auto& pair)
        {
            const fs::path& path = pair.second.Path;
            if (path != normal && !(isDirectory && IsInside(path, normal)))
                return false;

            Current().m_PathToHandle.erase(ToGenericUtf8(path));
            Current().m_SubAssets.erase(pair.first);
            return true;
        });

        ++Current().m_Revision;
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
            const auto it = Current().m_PathToHandle.find(ToGenericUtf8(change.Path));
            if (it == Current().m_PathToHandle.end()) continue;

            const auto asset = Current().m_Assets.find(it->second);
            if (asset == Current().m_Assets.end() || asset->second.Path != change.Path)
            {
                Current().m_PathToHandle.erase(it);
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
            if (Current().m_PathToHandle.contains(ToGenericUtf8(change.Path))) continue;

            const fs::path absolute = Current().m_AssetRoot / change.Path;

            AssetMetadata metadata;
            if (ReadMeta(GetMetaPath(absolute), metadata))
            {
                const auto moved = std::ranges::find(vanished, metadata.Handle, &std::pair<UUID, FileChange>::first);
                if (moved != vanished.end())
                {
                    relocate(moved, change.Path);
                    continue;
                }

                if (Current().m_Assets.contains(metadata.Handle))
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
                    fs::rename(GetMetaPath(Current().m_AssetRoot / moved->second.Path), GetMetaPath(absolute), error);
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
            const auto it = Current().m_PathToHandle.find(ToGenericUtf8(change.Path));
            if (it == Current().m_PathToHandle.end()) continue;

            const UUID handle = it->second;

            if (const auto asset = Current().m_Assets.find(handle); asset != Current().m_Assets.end() && asset->second.Type == AssetType::Model)
            {
                const AssetMetadata owner = asset->second;
                UnregisterSubAssets(handle);
                RegisterSubAssets(owner);
            }

            result.Modified.push_back(handle);
        }

        if (!result.IsEmpty())
            ++Current().m_Revision;

        return result;
    }

    bool AssetRegistry::IsWatchedFile(const fs::path& relativePath)
    {
        return !IsMetaFile(relativePath) && !IsTemporaryFile(relativePath);
    }

    bool AssetRegistry::Contains(const UUID handle) { return Current().m_Assets.contains(handle); }

    bool AssetRegistry::TryGetMetadata(const UUID handle, AssetMetadata& outMetadata)
    {
        const auto it = Current().m_Assets.find(handle);
        if (it == Current().m_Assets.end())
            return false;

        outMetadata = it->second;
        return true;
    }

    UUID AssetRegistry::GetHandle(const fs::path& relativePath)
    {
        const auto it = Current().m_PathToHandle.find(ToGenericUtf8(relativePath));
        return it != Current().m_PathToHandle.end() ? it->second : UUID(0);
    }

    fs::path AssetRegistry::Resolve(const UUID handle)
    {
        AssetMetadata metadata;
        if (!TryGetMetadata(handle, metadata))
            return {};

        return Current().m_AssetRoot / metadata.Path;
    }

    Result<std::vector<std::byte>> AssetRegistry::Read(const UUID handle)
    {
        const auto it = Current().m_Assets.find(handle);
        if (it == Current().m_Assets.end())
            return Unexpected("{} is not a known asset", static_cast<u64>(handle));

        return ReadFile(it->second.Path);
    }

    Result<std::vector<std::byte>> AssetRegistry::ReadFile(const fs::path& relativePath)
    {
        return GetSource().Read(relativePath);
    }

    Result<nlohmann::json> AssetRegistry::ReadJson(const UUID handle)
    {
        const auto it = Current().m_Assets.find(handle);
        if (it == Current().m_Assets.end())
            return Unexpected("{} is not a known asset", static_cast<u64>(handle));

        const Result<std::vector<std::byte>> bytes = ReadFile(it->second.Path);
        if (!bytes)
            return Unexpected(bytes.error());

        return ParseJson(*bytes, ToGenericUtf8(it->second.Path));
    }

    bool AssetRegistry::ContainsFile(const fs::path& relativePath)
    {
        if (Current().m_Archive)
            return Current().m_Archive->Contains(ToGenericUtf8(relativePath));

        std::error_code error;
        return fs::is_regular_file(Current().m_AssetRoot / relativePath, error);
    }

    AssetSource AssetRegistry::GetSource()
    {
        AssetSource source;
        source.m_Root = Current().m_AssetRoot;
        source.m_Archive = Current().m_Archive;
        return source;
    }

    std::vector<AssetMetadata> AssetRegistry::GetAssetsOfType(const AssetType type)
    {
        std::vector<AssetMetadata> result;
        for (const auto& [handle, metadata] : Current().m_Assets)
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
        const auto it = Current().m_SubAssets.find(owner);
        return it != Current().m_SubAssets.end() ? it->second : std::vector<UUID>{};
    }

    bool AssetRegistry::SetSettings(const UUID handle, AssetSettings settings)
    {
        const auto it = Current().m_Assets.find(handle);
        if (it == Current().m_Assets.end())
            return false;

        if (settings.index() != DefaultAssetSettings(it->second.Type).index())
        {
            CORE_ERROR("AssetRegistry::SetSettings: wrong settings type for '{}'", ToUtf8(it->second.Path));
            return false;
        }

        it->second.Settings = std::move(settings);
        WriteMeta(Current().m_AssetRoot / it->second.Path, it->second);

        const AssetMetadata owner = it->second;
        UnregisterSubAssets(handle);
        RegisterSubAssets(owner);

        ++Current().m_Revision;
        return true;
    }

    void AssetRegistry::MarkModified(const UUID handle)
    {
        if (Current().m_Assets.contains(handle))
            ++Current().m_Revision;
    }

    void AssetRegistry::Clear()
    {
        Current().m_AssetRoot.clear();
        Current().m_Assets.clear();
        Current().m_PathToHandle.clear();
        Current().m_SubAssets.clear();
        Current().m_Archive.reset();
        ++Current().m_Revision;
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
        Current().m_Assets[metadata.Handle] = metadata;
        Current().m_PathToHandle[ToGenericUtf8(metadata.Path)] = metadata.Handle;
        RegisterSubAssets(metadata);
        ++Current().m_Revision;
    }

    void AssetRegistry::Forget(const UUID handle)
    {
        const auto it = Current().m_Assets.find(handle);
        if (it == Current().m_Assets.end()) return;

        Current().m_PathToHandle.erase(ToGenericUtf8(it->second.Path));
        UnregisterSubAssets(handle);
        Current().m_Assets.erase(handle);
        ++Current().m_Revision;
    }

    void AssetRegistry::Relocate(const UUID handle, const fs::path& to)
    {
        const auto it = Current().m_Assets.find(handle);
        if (it == Current().m_Assets.end()) return;

        Current().m_PathToHandle.erase(ToGenericUtf8(it->second.Path));
        Current().m_PathToHandle[ToGenericUtf8(to)] = handle;
        it->second.Path = to;

        for (const UUID child : GetSubAssets(handle))
        {
            if (const auto sub = Current().m_Assets.find(child); sub != Current().m_Assets.end())
                sub->second.Path = to;
        }

        ++Current().m_Revision;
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

        std::vector<UUID>& children = Current().m_SubAssets[owner.Handle];

        const auto add = [&](const UUID id, std::string name)
        {
            if (!id.IsSet() || Current().m_Assets.contains(id))
            {
                CORE_ERROR("AssetRegistry: sprite {} of '{}' clashes with another asset and is skipped",
                           static_cast<u64>(id), ToGenericUtf8(owner.Path));
                return;
            }

            Current().m_Assets[id] = AssetMetadata{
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
        const auto it = Current().m_SubAssets.find(owner);
        if (it == Current().m_SubAssets.end()) return;

        for (const UUID child : it->second)
            Current().m_Assets.erase(child);

        Current().m_SubAssets.erase(it);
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

        std::vector<UUID>& children = Current().m_SubAssets[owner.Handle];

        const auto add = [&](const UUID id, const AssetType type, const usize index, std::string name,
                             AssetSettings settings)
        {
            if (Current().m_Assets.contains(id))
            {
                CORE_ERROR("AssetRegistry: {} {} of '{}' clashes with another asset and is skipped",
                           magic_enum::enum_name(type), static_cast<u64>(id), ToGenericUtf8(owner.Path));
                return;
            }

            Current().m_Assets[id] = AssetMetadata{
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
