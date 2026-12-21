#pragma once

#include <Engine/Core/Core.h>
#include <Engine/Core/Error.h>

#include <filesystem>
#include <span>
#include <string_view>

namespace ByteForge
{
    class EditorContext;

    class AssetOperations
    {
    public:
        explicit AssetOperations(EditorContext& context)
            : m_Context(context) {}

        Result<fs::path> CreateFolder(const fs::path& directory);
        Result<fs::path> Rename(const fs::path& from, std::string_view name);
        Result<fs::path> Move(const fs::path& from, const fs::path& directory);
        Result<> Trash(const fs::path& path);

        usize ImportExternal(std::span<const fs::path> sources, const fs::path& directory);

        Result<fs::path> Duplicate(const fs::path& path);

        [[nodiscard]] const char* GetTrashBlocker(const fs::path& path) const;

        [[nodiscard]] static bool CanMove(const fs::path& from, const fs::path& directory);
        [[nodiscard]] static fs::path MakeUniquePath(const fs::path& directory, std::string_view stem,
                                                     std::string_view extension);

    private:
        EditorContext& m_Context;
    };
}
