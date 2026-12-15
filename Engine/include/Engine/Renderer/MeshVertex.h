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
        glm::vec4 Tangent{ 1.0f, 0.0f, 0.0f, 1.0f };

        [[nodiscard]] static BufferLayout GetLayout()
        {
            return {
                { ShaderDataType::Float3, "Position" },
                { ShaderDataType::Float3, "Normal"   },
                { ShaderDataType::Float2, "TexCoord" },
                { ShaderDataType::Float4, "Tangent"  }
            };
        }
    };

    static_assert(sizeof(MeshVertex) == 12 * sizeof(f32), "MeshVertex must be tightly packed");
}
