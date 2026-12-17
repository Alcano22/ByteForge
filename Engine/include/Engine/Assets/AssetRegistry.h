#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Assets/AssetMetadata.h"
#include "Engine/Assets/DirectoryWatcher.h"
#include "Engine/Text/FontAtlasFile.h"

#include <nlohmann/json_fwd.hpp>

#include <atomic>
#include <cstddef>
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

    class BYTEFORGE_API AssetRegistry : NonCopyable
    {
    public:
        static constexpr const char* GameScriptsEntry = ".scripts/GameScripts.dll";

        static constexpr const char* MetaExtension = ".meta";

        AssetRegistry();
        ~AssetRegistry();

        [[nodiscard]] static std::string FontAtlasEntry(const UUID font)
        {
            return std::format(".fonts/{:016x}{}", static_cast<u64>(font), FontAtlasExtension);
        }

        [[nodiscard]] static bool IsMetaFile(const fs::path& path) { return path.extension() == MetaExtension; }

        static void Init(const fs::path& assetRoot);

        [[nodiscard]] static Result<> Mount(const fs::path& archive);

        [[nodiscard]] static const fs::path& GetAssetRoot() { return Current().m_AssetRoot; }
        [[nodiscard]] static u64 GetRevision() { return Current().m_Revision; }
        [[nodiscard]] static bool IsPacked() { return Current().m_Archive != nullptr; }

        static UUID Import(const fs::path& relativePath);
        static Result<> Move(const fs::path& from, const fs::path& to);
        static Result<> MoveToTrash(const fs::path& relativePath);

        static AssetSyncResult Synchronize(const FileChanges& changes);

        [[nodiscard]] static bool IsWatchedFile(const fs::path& relativePath);

        [[nodiscard]] static bool Contains(UUID handle);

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
        [[nodiscard]] static AssetRegistry& Current();

        static void WriteMeta(const fs::path& absolutePath, const AssetMetadata& metadata);
        [[nodiscard]] static bool ReadMeta(const fs::path& metaPath, AssetMetadata& outMetadata);

        static void Register(const AssetMetadata& metadata);
        static void Forget(UUID handle);
        static void Relocate(UUID handle, const fs::path& to);

        static void RegisterSubAssets(const AssetMetadata& owner);
        static void UnregisterSubAssets(UUID owner);

        static void RegisterModelSubAssets(const AssetMetadata& owner);

    private:
        fs::path m_AssetRoot;
        std::unordered_map<UUID, AssetMetadata> m_Assets;
        std::unordered_map<std::string, UUID> m_PathToHandle;
        std::unordered_map<UUID, std::vector<UUID>> m_SubAssets;
        Ref<PakArchive> m_Archive;

        u64 m_Revision = 0;

        // The only static state left: which instance is alive
        static std::atomic<AssetRegistry*> s_Current;
    };
}
