#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Mesh.h"

namespace ByteForge
{
    enum class PrimitiveShape : u8
    {
        Cube,
        Sphere,
        Plane
    };

    namespace MeshPrimitives
    {
        [[nodiscard]] BYTEFORGE_API Ref<Mesh> CreateCube(f32 size = 1.0f);
        [[nodiscard]] BYTEFORGE_API Ref<Mesh> CreateSphere(f32 diameter = 1.0f, u32 rings = 16, u32 sectors = 32);
        [[nodiscard]] BYTEFORGE_API Ref<Mesh> CreatePlane(f32 size = 1.0f);
        [[nodiscard]] BYTEFORGE_API Ref<Mesh> Create(PrimitiveShape shape);

        [[nodiscard]] BYTEFORGE_API Ref<Mesh> CreateFullscreenTriangle();
    }
}
