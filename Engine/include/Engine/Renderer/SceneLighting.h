#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/ShadowSettings.h"

#include <glm/glm.hpp>

#include <array>
#include <optional>
#include <span>

namespace ByteForge
{
    inline constexpr u32 MaxLights2D = 64;
    inline constexpr u32 MaxDirectionalLights = 4;
    inline constexpr u32 MaxLights3D = 64;
    inline constexpr u32 MaxShadowTiles = 48;

    struct SceneLight2D
    {
        glm::vec2 Position{ 0.0f };
        glm::vec2 Direction{ 1.0f, 0.0f };
        glm::vec3 Color{ 0.0f };
        f32 Radius = 0.0f;
        f32 InnerRadius = 0.0f;

        f32 CosOuter = -2.0f;
        f32 CosInner = -1.5f;
    };

    struct SceneDirectionalLight
    {
        glm::vec3 Direction{ 0.0f, -1.0f, 0.0f };
        glm::vec3 Color{ 0.0f };
        bool CastsShadows = false;
        f32 ShadowStrength = 1.0f;
        f32 ShadowDepthBias = 1.0f;
        f32 ShadowNormalBias = 1.0f;
    };

    struct SceneLight3D
    {
        glm::vec3 Position{ 0.0f };
        f32 Range = 0.0f;
        glm::vec3 Color{ 0.0f };
        glm::vec3 Direction{ 0.0f, 0.0f, -1.0f };

        f32 CosOuter = -2.0f;
        f32 CosInner = -1.5f;

        u64 Id = 0;
        bool CastsShadows = false;
        f32 ShadowStrength = 1.0f;
        f32 ShadowDepthBias = 1.0f;
        f32 ShadowNormalBias = 1.0f;
        i32 ShadowTile = -1;
    };

    struct SceneEnvironment
    {
        std::array<glm::vec3, 9> AmbientSH{};
        glm::vec3 SkyColor{ 0.0f };
        glm::vec3 HorizonColor{ 0.0f };
        glm::vec3 GroundColor{ 0.0f };

        glm::vec3 SunDirection{ 0.0f, 1.0f, 0.0f };
        glm::vec3 SunColor{ 0.0f };
        f32 SunCosOuter = 2.0f;
        f32 SunCosInner = 2.0f;
        glm::vec4 Specular{ 0.0f, 1.0f, 0.0f, 0.0f };
    };

    struct SceneShadows
    {
        std::array<glm::mat4, ShadowSettings::MaxCascades> Matrices{};
        std::array<glm::vec4, ShadowSettings::MaxCascades> Cascades{};
        glm::vec4 Params{ 0.0f };
        glm::vec4 Camera{ 0.0f };
        glm::vec4 Map{ 0.0f };
    };

    struct SceneShadowTile
    {
        glm::mat4 ViewProjection{ 1.0f };
        glm::vec4 Rect{ 0.0f };
    };

    struct SceneLocalShadows
    {
        std::span<const SceneShadowTile> Tiles;
        f32 AtlasTexel = 0.0f;
    };

    struct SceneMotion
    {
        glm::vec2 Jitter{ 0.0f };
        std::optional<glm::mat4> PreviousViewProjection;
    };

    struct SceneAmbientOcclusion
    {
        bool Enabled = false;
        bool SpecularOcclusion = false;
        bool Debug = false;
    };

    struct SceneLighting
    {
        glm::vec3 Ambient{ 0.03f };
        std::span<const SceneLight2D> Lights2D;
        std::span<const SceneDirectionalLight> DirectionalLights;
        std::span<const SceneLight3D> Lights3D;
        SceneEnvironment Environment;
        SceneShadows Shadows;
        SceneLocalShadows LocalShadows;
        SceneMotion Motion;
        SceneAmbientOcclusion AmbientOcclusion;
    };
}
