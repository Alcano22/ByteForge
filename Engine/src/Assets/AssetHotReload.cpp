#include "Engine/Assets/AssetHotReload.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Renderer/BuiltInShaders.h"

#include <system_error>
#include <vector>

namespace ByteForge
{
    namespace
    {
        fs::path Normalize(const fs::path& path)
        {
            std::error_code error;
            fs::path canonical = fs::weakly_canonical(path, error);
            return error ? path.lexically_normal() : canonical;
        }

        void AppendFiles(const DirectoryWatcher& watcher, const FileChanges& changes, std::vector<fs::path>& out)
        {
            for (const std::vector<FileChange>* list : { &changes.Added, &changes.Removed, &changes.Modified })
            {
                for (const FileChange& change : *list)
                    out.push_back(Normalize(watcher.GetRoot() / change.Path));
            }
        }
    }

    AssetHotReload::AssetHotReload()
        : m_Assets(AssetRegistry::GetAssetRoot(), &AssetRegistry::IsWatchedFile),
          m_EngineShaders(GetBuiltInShaderDirectory()) {}

    void AssetHotReload::Update(const f32 deltaSeconds)
    {
        m_SinceLastPoll += deltaSeconds;
        if (m_SinceLastPoll < PollInterval) return;

        m_SinceLastPoll = 0.0f;
        Poll();
    }

    void AssetHotReload::Poll()
    {
        const FileChanges assetChanges = m_Assets.Poll();
        const FileChanges shaderChanges = m_EngineShaders.Poll();
        if (assetChanges.IsEmpty() && shaderChanges.IsEmpty()) return;

        const AssetSyncResult sync = AssetRegistry::Synchronize(assetChanges);

        std::vector<UUID> changedAssets;
        changedAssets.insert(changedAssets.end(), sync.Added.begin(), sync.Added.end());
        changedAssets.insert(changedAssets.end(), sync.Moved.begin(), sync.Moved.end());
        changedAssets.insert(changedAssets.end(), sync.Modified.begin(), sync.Modified.end());

        std::vector<fs::path> changedFiles;
        AppendFiles(m_Assets, assetChanges, changedFiles);
        AppendFiles(m_EngineShaders, shaderChanges, changedFiles);

        AssetManager::ReloadChanged(changedAssets, changedFiles);
    }
}
