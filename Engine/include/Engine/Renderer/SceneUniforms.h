#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/SceneLighting.h"

#include <glm/glm.hpp>

#include <array>

namespace ByteForge
{
    struct GpuLight2D
    {
        glm::vec4 PositionRadius{ 0.0f };
        glm::vec4 Color{ 0.0f };
        glm::vec4 DirectionCone{ 0.0f };
    };
    static_assert(sizeof(GpuLight2D) == 48);

    struct GpuDirectionalLight
    {
        glm::vec4 Direction{ 0.0f };
        glm::vec4 Color{ 0.0f };
    };
    static_assert(sizeof(GpuDirectionalLight) == 32);

    struct GpuLight3D
    {
        glm::vec4 PositionRange{ 0.0f };
        glm::vec4 ColorInner{ 0.0f };
        glm::vec4 DirectionOuter{ 0.0f };
        glm::vec4 Shadow{ -1.0f, 0.0f, 0.0f, 0.0f };
    };
    static_assert(sizeof(GpuLight3D) == 64);

    struct GpuShadowTile
    {
        glm::mat4 ViewProjection{ 1.0f };
        glm::vec4 Rect{ 0.0f };
    };
    static_assert(sizeof(GpuShadowTile) == 80);

    struct SceneUniforms
    {
        glm::mat4 ViewProjection{ 1.0f };
        glm::vec4 CameraPosition{ 0.0f };
        glm::vec4 AmbientColor{ 0.0f };

        glm::uvec4 Light2DCount{ 0 };
        std::array<GpuLight2D, MaxLights2D> Lights2D{};

        glm::uvec4 Light3DCount{ 0 };
        std::array<GpuDirectionalLight, MaxDirectionalLights> DirectionalLights{};
        std::array<GpuLight3D, MaxLights3D> Lights3D{};

        std::array<glm::vec4, 9> AmbientSH{};
        glm::vec4 SkyColor{ 0.0f };
        glm::vec4 HorizonColor{ 0.0f };
        glm::vec4 GroundColor{ 0.0f };
        glm::vec4 SunDirection{ 0.0f };
        glm::vec4 SunColor{ 0.0f };
        glm::vec4 EnvironmentSpecular{ 0.0f };

        std::array<glm::mat4, ShadowSettings::MaxCascades> ShadowMatrices{};
        std::array<glm::vec4, ShadowSettings::MaxCascades> ShadowCascades{};
        glm::vec4 ShadowParams{ 0.0f };
        glm::vec4 ShadowCamera{ 0.0f };
        glm::vec4 ShadowMap{ 0.0f };

        glm::mat4 UnjitteredViewProjection{ 1.0f };
        glm::mat4 PreviousViewProjection{ 1.0f };

        glm::vec4 AmbientOcclusion{ 0.0f };

        std::array<GpuShadowTile, MaxShadowTiles> ShadowTiles{};
        glm::vec4 LocalShadowAtlas{ 0.0f };
    };
    static_assert(sizeof(SceneUniforms) == 112 + MaxLights2D * sizeof(GpuLight2D) + 16
                                               + MaxDirectionalLights * sizeof(GpuDirectionalLight)
                                               + MaxLights3D * sizeof(GpuLight3D)
                                               + 15 * sizeof(glm::vec4)
                                               + ShadowSettings::MaxCascades * (sizeof(glm::mat4) + sizeof(glm::vec4))
                                               + 3 * sizeof(glm::vec4)
                                               + 2 * sizeof(glm::mat4)
                                               + sizeof(glm::vec4)
                                               + MaxShadowTiles * sizeof(GpuShadowTile)
                                               + sizeof(glm::vec4));
}
