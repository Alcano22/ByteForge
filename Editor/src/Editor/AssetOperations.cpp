#include "Editor/AssetOperations.h"
#include "Editor/EditorContext.h"

#include <Engine/Core/Log.h>
#include <Engine/Core/FileSystem.h>
#include <Engine/Core/StringUtils.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/AssetType.h>
#include <Engine/Assets/AssetMetadata.h>
#include <Engine/Assets/AssetSettings.h>
#include <Engine/Assets/SpriteSheet.h>

#include <algorithm>
#include <format>
#include <optional>
#include <regex>
#include <string>
#include <system_error>
#include <variant>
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

        Result<> CopyWithoutMeta(const fs::path& from, const fs::path& to)
        {
            std::error_code error;
            if (!fs::is_directory(from, error))
            {
                if (!fs::copy_file(from, to, fs::copy_options::none, error))
                    return Unexpected(error.message());
                return {};
            }

            if (!fs::create_directory(to, error))
                return Unexpected(error.message());

            for (auto it = fs::directory_iterator(from, error); !error && it != fs::directory_iterator(); it.increment(error))
            {
                if (AssetRegistry::IsMetaFile(it->path())) continue;

                if (Result<> copied = CopyWithoutMeta(it->path(), to / it->path().filename()); !copied)
                    return copied;
            }

            if (error)
                return Unexpected(error.message());
            return {};
        }

        void ImportCopied(const fs::path& relativePath)
        {
            const fs::path absolutePath = AssetRegistry::GetAssetRoot() / relativePath;

            std::error_code error;
            if (!fs::is_directory(absolutePath, error))
            {
                if (AssetRegistry::IsWatchedFile(relativePath))
                    AssetRegistry::Import(relativePath);
                return;
            }

            for (auto it = fs::recursive_directory_iterator(absolutePath, error);
                 !error && it != fs::recursive_directory_iterator(); it.increment(error))
            {
                if (!it->is_regular_file()) continue;

                const fs::path file = relativePath / it->path().lexically_relative(absolutePath);
                if (AssetRegistry::IsWatchedFile(file))
                    AssetRegistry::Import(file);
            }
        }

        void CopySettings(const fs::path& from, const fs::path& to)
        {
            const UUID copy = AssetRegistry::GetHandle(to);

            AssetMetadata source;
            if (!copy.IsSet() || !AssetRegistry::TryGetMetadata(AssetRegistry::GetHandle(from), source)) return;

            AssetSettings settings = source.Settings;
            if (auto* texture = std::get_if<TextureAssetSettings>(&settings))
            {
                for (SpriteRegion& sprite : texture->Sprites)
                    sprite.Id = UUID();
            }

            AssetRegistry::SetSettings(copy, std::move(settings));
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
        if (name.ends_with(AssetRegistry::MetaExtension))
            return Unexpected("'.meta' is reserved for asset metadata");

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

        if (IsSameOrInsideDirectory(directory, from))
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

    usize AssetOperations::ImportExternal(const std::span<const fs::path> sources, const fs::path& directory)
    {
        const fs::path& root = AssetRegistry::GetAssetRoot();
        usize imported = 0;
        bool hasScripts = false;

        for (const fs::path& source : sources)
        {
            const std::string name = ToUtf8(source.filename());

            std::error_code error;
            const bool isDirectory = fs::is_directory(source, error);
            if (!isDirectory && !fs::is_regular_file(source, error))
            {
                APP_ERROR("Cannot import '{}': it is neither a file nor a folder", name);
                continue;
            }

            if (AssetRegistry::IsMetaFile(source)) continue;

            if (isDirectory && IsSameOrInsideDirectory(fs::weakly_canonical(root / directory, error),
                                                       fs::weakly_canonical(source, error)))
            {
                APP_ERROR("Cannot import '{}' into itself", name);
                continue;
            }

            const fs::path target = isDirectory ? MakeUniquePath(directory, name, "")
                                                : MakeUniquePath(directory, ToUtf8(source.stem()),
                                                                 ToUtf8(source.extension()));

            if (const Result<> copied = CopyWithoutMeta(source, root / target); !copied)
            {
                APP_ERROR("Cannot import '{}': {}", name, copied.error());
                continue;
            }

            ImportCopied(target);
            hasScripts |= ContainsScripts(root / target);
            ++imported;
        }

        if (imported > 0)
            APP_INFO("Imported {} item(s) into 'Assets/{}'", imported, ToGenericUtf8(directory));

        if (hasScripts)
            m_Context.Scripts.RequestReload();

        return imported;
    }

    Result<fs::path> AssetOperations::Duplicate(const fs::path& path)
    {
        const fs::path& root = AssetRegistry::GetAssetRoot();

        if (ContainsScripts(root / path))
            return Unexpected("C# scripts cannot be duplicated, the copy would declare the same class twice");

        std::error_code error;
        const bool isDirectory = fs::is_directory(root / path, error);
        const fs::path copy = isDirectory ? MakeUniquePath(path.parent_path(), ToUtf8(path.filename()), "")
                                          : MakeUniquePath(path.parent_path(), ToUtf8(path.stem()),
                                                           ToUtf8(path.extension()));

        if (const Result<> copied = CopyWithoutMeta(root / path, root / copy); !copied)
            return Unexpected(copied.error());

        ImportCopied(copy);

        if (!isDirectory)
        {
            CopySettings(path, copy);
            return copy;
        }

        for (auto it = fs::recursive_directory_iterator(root / copy, error);
             !error && it != fs::recursive_directory_iterator(); it.increment(error))
        {
            if (!it->is_regular_file()) continue;

            const fs::path relative = it->path().lexically_relative(root / copy);
            CopySettings(path / relative, copy / relative);
        }
        return copy;
    }

    const char* AssetOperations::GetTrashBlocker(const fs::path& path) const
    {
        if (!m_Context.IsEditing())
            return "stop play mode first";

        const SceneDocument& document = m_Context.Document;
        if (const fs::path scene = document.GetScenePath(); !scene.empty() && IsSameOrInsideDirectory(scene, path))
            return "the open scene would be deleted, open another scene first";

        if (document.IsEditingPrefab())
        {
            if (const fs::path prefab = document.GetPath(); !prefab.empty() && IsSameOrInsideDirectory(prefab, path))
                return "the prefab you are editing would be deleted, close it first";
        }

        return nullptr;
    }

    bool AssetOperations::CanMove(const fs::path& from, const fs::path& directory)
    {
        return from.parent_path() != directory && !IsSameOrInsideDirectory(directory, from);
    }

    fs::path AssetOperations::MakeUniquePath(const fs::path& directory, const std::string_view stem,
                                             const std::string_view extension)
    {
        const fs::path folder = AssetRegistry::GetAssetRoot() / directory;

        const std::string name = MakeUniqueName(stem, [&](const std::string& candidate)
        {
            std::error_code error;
            return fs::exists(folder / PathFromUtf8(std::format("{}{}", candidate, extension)), error);
        });

        return directory / PathFromUtf8(std::format("{}{}", name, extension));
    }
}
