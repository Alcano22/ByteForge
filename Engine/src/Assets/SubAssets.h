#pragma once

#include "Engine/Assets/AssetMetadata.h"

#include <vector>

namespace ByteForge
{
    class AssetSource;

    [[nodiscard]] std::vector<AssetMetadata> CollectSubAssets(const AssetMetadata& owner, const AssetSource& source);
}
