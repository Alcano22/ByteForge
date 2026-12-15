#include "Assets/AssetStores.h"
#include "Assets/ModelStore.h"

#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/Utf8.h"

#include <cctype>
#include <format>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace ByteForge
{
    namespace
    {
        std::string MakeFileStem(const std::string_view name, const std::string_view fallback = "Material")
        {
            std::string stem;
            for (const char c : name)
            {
                const bool forbidden = std::iscntrl(static_cast<u8>(c)) != 0 ||
                                       std::string_view(R"(<>:"/\|?*)").find(c) != std::string_view::npos;
                stem.push_back(forbidden ? '_' : c);
            }

            while (!stem.empty() && (stem.back() == ' ' || stem.back() == '.'))
                stem.pop_back();
            return stem.empty() ? std::string(fallback) : stem;
        }

        Result<> WriteBinaryFile(const fs::path& path, const std::span<const std::byte> bytes)
        {
            std::ofstream stream(path, std::ios::binary | std::ios::trunc);
            if (!stream)
                return Unexpected("cannot open the file for writing");

            stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!stream)
                return Unexpected("cannot write the file");
            return {};
        }

        fs::path MakeUniqueAssetPath(const fs::path& folder, const std::string& stem, const std::string_view extension)
        {
            std::error_code error;
            fs::path path = folder / PathFromUtf8(stem + std::string(extension));
            for (usize i = 1; fs::exists(AssetRegistry::GetAssetRoot() / path, error); ++i)
                path = folder / PathFromUtf8(std::format("{} {}{}", stem, i, extension));
            return path;
        }
    }

    Result<usize> AssetManager::ExtractModelMaterials(const UUID handle)
    {
        if (AssetRegistry::IsPacked())
            return Unexpected("materials can only be extracted in the editor");

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Model)
            return Unexpected("{} is not a model", static_cast<u64>(handle));

        const Ref<const ModelData> model = LoadModel(handle);
        if (model->Materials.empty())
            return Unexpected("'{}' has no materials", ToGenericUtf8(metadata.Path));

        const auto* stored = metadata.GetSettings<ModelAssetSettings>();
        ModelAssetSettings settings = stored != nullptr ? *stored : ModelAssetSettings{};

        const fs::path folder = metadata.Path.parent_path() / PathFromUtf8(ToUtf8(metadata.Path.stem()) + " Materials");
        std::error_code error;
        fs::create_directories(AssetRegistry::GetAssetRoot() / folder, error);
        if (error)
            return Unexpected("cannot create '{}': {}", ToGenericUtf8(folder), error.message());

        usize extracted = 0;
        std::string failure;
        for (usize i = 0; i < model->Materials.size(); ++i)
        {
            const auto index = static_cast<u32>(i);

            AssetMetadata existing;
            if (const auto it = settings.RemappedMaterials.find(index);
                it != settings.RemappedMaterials.end() && AssetRegistry::TryGetMetadata(it->second, existing))
                continue;

            const fs::path path = MakeUniqueAssetPath(folder, MakeFileStem(model->Materials[i].Name), MaterialExtension);
            const MaterialData data = BuildModelMaterial(metadata, *model, i, false);

            if (const auto written = WriteJsonFile(AssetRegistry::GetAssetRoot() / path, SerializeMaterial(data)); !written)
            {
                failure = std::format("cannot write '{}': {}", ToGenericUtf8(path), written.error());
                break;
            }

            const UUID material = AssetRegistry::Import(path);
            if (!material.IsSet())
            {
                failure = std::format("cannot import '{}'", ToGenericUtf8(path));
                break;
            }

            settings.RemappedMaterials[index] = material;
            ++extracted;
        }

        if (extracted > 0)
            AssetRegistry::SetSettings(handle, std::move(settings));

        AssetStores::Models().InvalidateMeshMaterials();

        if (!failure.empty())
            return Unexpected(std::move(failure));
        return extracted;
    }

    Result<usize> AssetManager::ExtractModelTextures(const UUID handle)
    {
        if (AssetRegistry::IsPacked())
            return Unexpected("textures can only be extracted in the editor");

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Model)
            return Unexpected("{} is not a model", static_cast<u64>(handle));

        const Result<std::vector<std::byte>> file = AssetRegistry::ReadFile(metadata.Path);
        if (!file)
            return Unexpected(file.error());

        const Ref<const ModelData> model = LoadModel(handle);
        const auto* stored = metadata.GetSettings<ModelAssetSettings>();
        ModelAssetSettings settings = stored != nullptr ? *stored : ModelAssetSettings{};

        const fs::path directory = metadata.Path.parent_path();
        const ModelFileReader readFile = [&directory](const fs::path& relative)
        {
            return AssetRegistry::ReadFile((directory / relative).lexically_normal());
        };

        const fs::path folder = directory / PathFromUtf8(ToUtf8(metadata.Path.stem()) + " Textures");

        usize extracted = 0;
        std::string failure;
        for (usize i = 0; i < model->Images.size(); ++i)
        {
            const ModelImageData& image = model->Images[i];
            if (!image.Uri.empty() || image.Extension.empty()) continue;

            const auto index = static_cast<u32>(i);
            AssetMetadata existing;
            if (const auto it = settings.ExtractedTextures.find(index);
                it != settings.ExtractedTextures.end() && AssetRegistry::TryGetMetadata(it->second, existing))
                continue;

            const Result<std::vector<std::byte>> bytes = ReadModelImage(*file, readFile, i);
            if (!bytes)
            {
                failure = std::format("cannot read image '{}': {}", image.Name, bytes.error());
                break;
            }

            std::error_code error;
            fs::create_directories(AssetRegistry::GetAssetRoot() / folder, error);
            if (error)
            {
                failure = std::format("cannot create '{}': {}", ToGenericUtf8(folder), error.message());
                break;
            }

            const fs::path path = MakeUniqueAssetPath(folder, MakeFileStem(image.Name, "Texture"), image.Extension);
            if (const Result<> written = WriteBinaryFile(AssetRegistry::GetAssetRoot() / path, *bytes); !written)
            {
                failure = std::format("cannot write '{}': {}", ToGenericUtf8(path), written.error());
                break;
            }

            const UUID texture = AssetRegistry::Import(path);
            if (!texture.IsSet())
            {
                failure = std::format("cannot import '{}'", ToGenericUtf8(path));
                break;
            }

            AssetRegistry::SetSettings(texture, GetModelTextureSettings(image.Usage));
            settings.ExtractedTextures[index] = texture;
            ++extracted;
        }

        if (extracted > 0)
        {
            AssetRegistry::SetSettings(handle, std::move(settings));
            Reload(handle);
        }

        if (!failure.empty())
            return Unexpected(std::move(failure));
        return extracted;
    }
}
