#pragma once

#include "Engine/Assets/AssetMetadata.h"
#include "Engine/Scene/UUID.h"

namespace ByteForge
{
    class AssetStore
    {
    public:
        virtual ~AssetStore() = default;

        [[nodiscard]] virtual bool Contains(UUID handle) const = 0;

        virtual void Reload(UUID handle, const AssetMetadata& metadata) = 0;

        virtual void Update() {}

        virtual void Clear() = 0;
    };
}
