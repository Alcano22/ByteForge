#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Texture2D.h"

#include <glm/glm.hpp>

#include <optional>

namespace ByteForge
{
    class MaterialAsset;

    struct AlphaCutout
    {
        Ref<Texture2D> Texture;
        glm::vec4 UVTransform{ 1.0f, 1.0f, 0.0f, 0.0f };
        f32 Cutoff = 0.0f;
        f32 Alpha = 1.0f;
    };

    namespace MeshMaterialQueries
    {
        [[nodiscard]] std::optional<AlphaCutout> FindAlphaCutout(const MaterialAsset* material);
        [[nodiscard]] bool IsTransparentSurface(const MaterialAsset& material);
        [[nodiscard]] bool UsesTransmission(const MaterialAsset& material);
    }
}
