#pragma once

#include "Engine/Assets/AssetMetadata.h"

#include <cstddef>
#include <span>
#include <string_view>

namespace ByteForge::MetaFile
{
    [[nodiscard]] fs::path GetPath(const fs::path& assetPath);

    [[nodiscard]] bool Read(const fs::path& metaPath, AssetMetadata& outMetadata);
    [[nodiscard]] bool Parse(std::span<const std::byte> bytes, std::string_view source, AssetMetadata& outMetadata);

    void Write(const fs::path& assetPath, const AssetMetadata& metadata);
}
