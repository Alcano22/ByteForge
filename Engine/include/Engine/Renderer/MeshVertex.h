#pragma once

#include "Engine/Renderer/Buffer.h"

#include <glm/glm.hpp>

namespace ByteForge
{
    struct MeshVertex
    {
        glm::vec3 Position{ 0.0f };
        glm::vec3 Normal{ 0.0f };
        glm::vec2 TexCoord{ 0.0f };

        [[nodiscard]] static BufferLayout GetLayout()
        {
            return {
                { ShaderDataType::Float3, "Position" },
                { ShaderDataType::Float3, "Normal"   },
                { ShaderDataType::Float2, "TexCoord" }
            };
        }
    };

    static_assert(sizeof(MeshVertex) == 8 * sizeof(f32), "MeshVertex must be tightly packed");
}
