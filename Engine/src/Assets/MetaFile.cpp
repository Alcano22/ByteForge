#include "Assets/MetaFile.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Core/FileSystem.h"
#include "Engine/Core/Log.h"

#include <nlohmann/json.hpp>

#include <system_error>

namespace ByteForge::MetaFile
{
    namespace
    {
        bool ParseJsonData(const nlohmann::json& data, AssetMetadata& outMetadata)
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
    }

    fs::path GetPath(const fs::path& assetPath)
    {
        fs::path metaPath = assetPath;
        metaPath += AssetRegistry::MetaExtension;
        return metaPath;
    }

    bool Read(const fs::path& metaPath, AssetMetadata& outMetadata)
    {
        std::error_code error;
        if (!fs::exists(metaPath, error))
            return false;

        const Result<nlohmann::json> data = ReadJsonFile(metaPath);
        if (!data)
        {
            CORE_ERROR("MetaFile: {}", data.error());
            return false;
        }

        return ParseJsonData(*data, outMetadata);
    }

    bool Parse(const std::span<const std::byte> bytes, const std::string_view source, AssetMetadata& outMetadata)
    {
        const Result<nlohmann::json> json = ParseJson(bytes, source);
        return json && ParseJsonData(*json, outMetadata);
    }

    void Write(const fs::path& assetPath, const AssetMetadata& metadata)
    {
        nlohmann::json data;
        data["uuid"] = static_cast<u64>(metadata.Handle);
        data["type"] = AssetTypeToString(metadata.Type);
        data["settings"] = SerializeAssetSettings(metadata.Settings);

        if (const auto written = WriteJsonFile(GetPath(assetPath), data); !written)
            CORE_ERROR("MetaFile: {}", written.error());
    }
}
