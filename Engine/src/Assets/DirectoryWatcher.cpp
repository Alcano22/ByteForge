#include "Engine/Assets/DirectoryWatcher.h"

#include <set>
#include <system_error>
#include <utility>

namespace ByteForge
{
    DirectoryWatcher::DirectoryWatcher(fs::path root, Filter filter)
        : m_Root(std::move(root)), m_Filter(std::move(filter))
    {
        m_Known = Scan().value_or(Snapshot{});
        m_Previous = m_Known;
    }

    FileChanges DirectoryWatcher::Poll()
    {
        std::optional<Snapshot> current = Scan();
        if (!current)
            return {};

        std::set<fs::path> paths;
        for (const Snapshot* snapshot : { &*current, &m_Previous, &m_Known })
        {
            for (const auto& [path, stamp] : *snapshot)
                paths.insert(path);
        }

        const auto find = [](const Snapshot& snapshot, const fs::path& path) -> std::optional<FileStamp>
        {
            const auto it = snapshot.find(path);
            return it != snapshot.end() ? std::optional(it->second) : std::nullopt;
        };

        FileChanges changes;
        for (const fs::path& path : paths)
        {
            const std::optional<FileStamp> now = find(*current, path);
            const std::optional<FileStamp> before = find(m_Previous, path);
            const std::optional<FileStamp> known = find(m_Known, path);

            if (now != before || now == known) continue;

            if (!known)
            {
                changes.Added.push_back({ path, *now });
                m_Known.emplace(path, *now);
            } else if (!now)
            {
                changes.Removed.push_back({ path, *known });
                m_Known.erase(path);
            } else
            {
                changes.Modified.push_back({ path, *now });
                m_Known[path] = *now;
            }
        }

        m_Previous = std::move(*current);
        return changes;
    }

    std::optional<DirectoryWatcher::Snapshot> DirectoryWatcher::Scan() const
    {
        Snapshot snapshot;

        std::error_code error;
        if (!fs::is_directory(m_Root, error))
            return snapshot;

        auto it = fs::recursive_directory_iterator(m_Root, fs::directory_options::skip_permission_denied, error);
        for (; !error && it != fs::recursive_directory_iterator(); it.increment(error))
        {
            std::error_code entryError;
            if (!it->is_regular_file(entryError)) continue;

            fs::path relative = it->path().lexically_relative(m_Root);
            if (m_Filter && !m_Filter(relative)) continue;

            const fs::file_time_type writeTime = it->last_write_time(entryError);
            if (entryError) continue;

            const std::uintmax_t size = it->file_size(entryError);
            if (entryError) continue;

            snapshot.emplace(std::move(relative), FileStamp{ writeTime, size });
        }

        if (error)
            return std::nullopt;

        return snapshot;
    }
}
