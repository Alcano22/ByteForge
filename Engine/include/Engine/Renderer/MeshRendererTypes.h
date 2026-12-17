#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Math/AABB.h"
#include "Engine/Renderer/ImageFormat.h"
#include "Engine/Renderer/Mesh.h"

#include <glm/glm.hpp>

namespace ByteForge
{
    struct MeshRendererSpec
    {
        ImageFormat ColorFormat    = ImageFormat::Swapchain;
        ImageFormat VelocityFormat = ImageFormat::None;
        ImageFormat DepthFormat    = ImageFormat::None;
        ImageFormat EntityIdFormat = ImageFormat::None;
    };

    struct ShadowCaster
    {
        Ref<Mesh> Geometry;
        usize Submesh = 0;
        Ref<MaterialAsset> Material;
        glm::mat4 Transform{ 1.0f };
        AABB Bounds;
    };

    enum class MeshShading : u8
    {
        Wireframe,
        Flat,
        Shaded,
        Full
    };
}
