#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/AssetMetadata.h"
#include "Engine/Assets/DirectoryWatcher.h"
#include "Engine/Text/FontAtlasFile.h"

#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <string>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    class PakArchive;

    struct AssetSyncResult
    {
        std::vector<UUID> Added;
        std::vector<UUID> Moved;
        std::vector<UUID> Removed;
        std::vector<UUID> Modified;

        [[nodiscard]] bool IsEmpty() const
        {
            return Added.empty() && Moved.empty() && Removed.empty() && Modified.empty();
        }
    };

    class BYTEFORGE_API AssetSource
    {
    public:
        [[nodiscard]] Result<std::vector<std::byte>> Read(const fs::path& relativePath) const;

    private:
        friend class AssetRegistry;

        fs::path m_Root;
        Ref<const PakArchive> m_Archive;
    };

    class BYTEFORGE_API AssetRegistry
    {
    public:
        static constexpr const char* GameScriptsEntry = ".scripts/GameScripts.dll";

        static constexpr const char* MetaExtension = ".meta";

        [[nodiscard]] static std::string FontAtlasEntry(const UUID font)
        {
            return std::format(".fonts/{:016x}{}", static_cast<u64>(font), FontAtlasExtension);
        }

        [[nodiscard]] static bool IsMetaFile(const fs::path& path) { return path.extension() == MetaExtension; }

        static void Init(const fs::path& assetRoot);

        [[nodiscard]] static Result<> Mount(const fs::path& archive);

        [[nodiscard]] static const fs::path& GetAssetRoot() { return s_AssetRoot; }
        [[nodiscard]] static u64 GetRevision() { return s_Revision; }
        [[nodiscard]] static bool IsPacked() { return s_Archive != nullptr; }

        static UUID Import(const fs::path& relativePath);
        static Result<> Move(const fs::path& from, const fs::path& to);
        static Result<> MoveToTrash(const fs::path& relativePath);

        static AssetSyncResult Synchronize(const FileChanges& changes);

        [[nodiscard]] static bool IsWatchedFile(const fs::path& relativePath);

        [[nodiscard]] static bool TryGetMetadata(UUID handle, AssetMetadata& outMetadata);
        [[nodiscard]] static UUID GetHandle(const fs::path& relativePath);

        [[nodiscard]] static fs::path Resolve(UUID handle);

        [[nodiscard]] static Result<std::vector<std::byte>> Read(UUID handle);
        [[nodiscard]] static Result<std::vector<std::byte>> ReadFile(const fs::path& relativePath);
        [[nodiscard]] static Result<nlohmann::json> ReadJson(UUID handle);
        [[nodiscard]] static bool ContainsFile(const fs::path& relativePath);
        [[nodiscard]] static AssetSource GetSource();

        [[nodiscard]] static std::vector<AssetMetadata> GetAssetsOfType(AssetType type);
        [[nodiscard]] static std::vector<UUID> GetSubAssets(UUID owner);

        static bool SetSettings(UUID handle, AssetSettings settings);

        static void MarkModified(UUID handle);

        static void Clear();

    private:
        static void WriteMeta(const fs::path& absolutePath, const AssetMetadata& metadata);
        [[nodiscard]] static bool ReadMeta(const fs::path& metaPath, AssetMetadata& outMetadata);

        static void Register(const AssetMetadata& metadata);
        static void Forget(UUID handle);
        static void Relocate(UUID handle, const fs::path& to);

        static void RegisterSubAssets(const AssetMetadata& owner);
        static void UnregisterSubAssets(UUID owner);

        static void RegisterModelSubAssets(const AssetMetadata& owner);

    private:
        static fs::path s_AssetRoot;
        static std::unordered_map<UUID, AssetMetadata> s_Assets;
        static std::unordered_map<std::string, UUID> s_PathToHandle;
        static std::unordered_map<UUID, std::vector<UUID>> s_SubAssets;
        static Ref<PakArchive> s_Archive;

        static u64 s_Revision;
    };
}
