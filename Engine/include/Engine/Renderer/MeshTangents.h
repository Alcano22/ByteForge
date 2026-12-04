#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/MeshVertex.h"

#include <vector>

namespace ByteForge
{
    BYTEFORGE_API void GenerateTangents(std::vector<MeshVertex>& vertices, std::vector<u32>& indices);
}
