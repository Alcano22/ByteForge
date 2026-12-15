#pragma once

#include "Engine/Core/Core.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace ByteForge
{
    struct FileStamp
    {
        fs::file_time_type WriteTime{};
        std::uintmax_t Size = 0;

        bool operator==(const FileStamp&) const = default;
    };

    struct FileChange
    {
        fs::path Path;
        FileStamp Stamp;
    };

    struct FileChanges
    {
        std::vector<FileChange> Added;
        std::vector<FileChange> Removed;
        std::vector<FileChange> Modified;

        [[nodiscard]] bool IsEmpty() const { return Added.empty() && Removed.empty() && Modified.empty(); }
    };

    class BYTEFORGE_API DirectoryWatcher
    {
    public:
        using Filter = std::function<bool(const fs::path& relativePath)>;

        explicit DirectoryWatcher(fs::path root, Filter filter = {});

        [[nodiscard]] FileChanges Poll();

        [[nodiscard]] const fs::path& GetRoot() const { return m_Root; }

    private:
        using Snapshot = std::map<fs::path, FileStamp>;

        [[nodiscard]] std::optional<Snapshot> Scan() const;

    private:
        fs::path m_Root;
        Filter m_Filter;

        Snapshot m_Known;
        Snapshot m_Previous;
    };
}
