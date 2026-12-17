#include "Editor/AssetOperations.h"
#include "Editor/EditorContext.h"

#include <Engine/Core/FileSystem.h>
#include <Engine/Core/Log.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/AssetType.h>

#include <algorithm>
#include <format>
#include <optional>
#include <regex>
#include <string>
#include <system_error>
#include <vector>

namespace ByteForge
{
    namespace
    {
        bool ContainsScripts(const fs::path& absolutePath)
        {
            std::error_code error;
            if (!fs::is_directory(absolutePath, error))
                return absolutePath.extension() == ".cs";

            for (auto it = fs::recursive_directory_iterator(absolutePath, error);
                 !error && it != fs::recursive_directory_iterator(); it.increment(error))
            {
                if (it->path().extension() == ".cs")
                    return true;
            }
            return false;
        }

        const char* ValidateFileName(const std::string_view name)
        {
            if (name.empty())
                return "the name is empty";
            if (name == "." || name == "..")
                return "the name is reserved";
            if (name.find_first_of("/\\:*?\"<>|") != std::string_view::npos)
                return "the name must not contain / \\ : * ? \" < > |";
            if (name.ends_with(".meta"))
                return "'.meta' is reserved for asset metadata";
            return nullptr;
        }

        bool IsCSharpIdentifier(const std::string_view name)
        {
            if (name.empty() || (name.front() >= '0' && name.front() <= '9'))
                return false;

            return std::ranges::all_of(name, [](const char c)
            {
                return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
            });
        }

        bool IsCSharpScript(const fs::path& path)
        {
            return AssetTypeFromExtension(ToUtf8(path.extension())) == AssetType::Script;
        }

        void RenameScriptClass(const fs::path& relativePath,
                               const std::string_view oldName, const std::string_view newName)
        {
            if (!IsCSharpIdentifier(oldName)) return;

            const fs::path file = AssetRegistry::GetAssetRoot() / relativePath;
            const Result<std::vector<std::byte>> bytes = ReadBinaryFile(file);
            if (!bytes)
            {
                APP_WARN("Renamed '{}', but cannot read it to rename the class: {}",
                         ToGenericUtf8(relativePath), bytes.error());
                return;
            }

            std::string source(reinterpret_cast<const char*>(bytes->data()), bytes->size());
            const std::regex declaration(std::format(R"(\bclass\s+{}\b)", oldName));

            std::smatch match;
            if (!std::regex_search(source, match, declaration))
            {
                APP_WARN("Renamed '{}', but it declares no class '{}', rename the class to '{}' yourself",
                         ToGenericUtf8(relativePath), oldName, newName);
                return;
            }

            const usize position = static_cast<usize>(match.position(0));
            const usize length = static_cast<usize>(match.length(0));
            if (std::regex_search(source.cbegin() + static_cast<std::ptrdiff_t>(position + length), source.cend(), declaration))
            {
                APP_WARN("Renamed '{}', but it declares more than one class '{}', rename the right one to '{}' yourself",
                         ToGenericUtf8(relativePath), oldName, newName);
                return;
            }

            source.replace(position, length, std::format("class {}", newName));
            if (const Result<> written = WriteFileAtomic(file, source); !written)
                APP_WARN("Renamed '{}', but cannot rename the class: {}", ToGenericUtf8(relativePath), written.error());
        }
    }

    Result<fs::path> AssetOperations::CreateFolder(const fs::path& directory)
    {
        const fs::path path = MakeUniquePath(directory, "New Folder", "");

        std::error_code error;
        if (!fs::create_directory(AssetRegistry::GetAssetRoot() / path, error))
            return Unexpected(error.message());

        return path;
    }

    Result<fs::path> AssetOperations::Rename(const fs::path& from, const std::string_view name)
    {
        std::error_code error;
        const bool isDirectory = fs::is_directory(AssetRegistry::GetAssetRoot() / from, error);

        fs::path newFileName = PathFromUtf8(name);
        if (!isDirectory)
            newFileName += from.extension();
        if (newFileName == from.filename())
            return from;

        if (const char* invalid = ValidateFileName(name))
            return Unexpected("{}", invalid);

        const bool isScript = !isDirectory && IsCSharpScript(from);
        if (isScript && !IsCSharpIdentifier(name))
        {
            return Unexpected("a script name is its class name, so only letters, digits and _ "
                              "are allowed and it must not start with a digit");
        }

        const fs::path to = from.parent_path() / newFileName;
        if (const Result<> moved = AssetRegistry::Move(from, to); !moved)
            return Unexpected(moved.error());

        if (isScript)
        {
            RenameScriptClass(to, ToUtf8(from.stem()), name);
            m_Context.Scripts.RequestReload();
        }

        return to;
    }

    Result<fs::path> AssetOperations::Move(const fs::path& from, const fs::path& directory)
    {
        if (from.parent_path() == directory)
            return from;

        if (IsSameOrInside(directory, from))
            return Unexpected("a folder cannot be moved into itself");

        const fs::path to = directory / from.filename();
        if (const Result<> moved = AssetRegistry::Move(from, to); !moved)
            return Unexpected(moved.error());

        return to;
    }

    Result<> AssetOperations::Trash(const fs::path& path)
    {
        if (const char* blocker = GetTrashBlocker(path))
            return Unexpected("{}", blocker);

        const bool hadScripts = ContainsScripts(AssetRegistry::GetAssetRoot() / path);

        if (Result<> trashed = AssetRegistry::MoveToTrash(path); !trashed)
            return trashed;

        APP_INFO("Moved '{}' to the trash", ToGenericUtf8(path));

        Selection& selection = m_Context.SelectionContext;
        if (const std::optional<UUID> asset = selection.GetAsset(); asset && !AssetRegistry::Contains(*asset))
            selection.Clear();

        if (hadScripts)
            m_Context.Scripts.RequestReload();

        return {};
    }

    const char* AssetOperations::GetTrashBlocker(const fs::path& path) const
    {
        if (!m_Context.IsEditing())
            return "stop play mode first";

        const SceneDocument& document = m_Context.Document;
        if (const fs::path scene = document.GetScenePath(); !scene.empty() && IsSameOrInside(scene, path))
            return "the open scene would be deleted, open another scene first";

        if (document.IsEditingPrefab())
        {
            if (const fs::path prefab = document.GetPath(); !prefab.empty() && IsSameOrInside(prefab, path))
                return "the prefab you are editing would be deleted, close it first";
        }

        return nullptr;
    }

    bool AssetOperations::CanMove(const fs::path& from, const fs::path& directory)
    {
        return from.parent_path() != directory && !IsSameOrInside(directory, from);
    }

    bool AssetOperations::IsSameOrInside(const fs::path& path, const fs::path& directory)
    {
        const auto [directoryIt, pathIt] = std::mismatch(directory.begin(), directory.end(),
                                                         path.begin(), path.end());
        return directoryIt == directory.end();
    }

    fs::path AssetOperations::MakeUniquePath(const fs::path& directory, const std::string_view stem,
                                             const std::string_view extension)
    {
        const fs::path& root = AssetRegistry::GetAssetRoot();
        std::error_code error;

        for (i32 index = 0;; ++index)
        {
            const std::string name = index == 0 ? std::format("{}{}", stem, extension)
                                                : std::format("{} {}{}", stem, index, extension);
            fs::path candidate = directory / PathFromUtf8(name);
            if (!fs::exists(root / candidate, error))
                return candidate;
        }
    }
}
