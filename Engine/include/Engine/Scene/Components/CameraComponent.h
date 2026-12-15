#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Tonemapping.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    enum class CameraProjection : u8
    {
        Orthographic,
        Perspective
    };

    enum class CameraBackground : u8
    {
        SolidColor,
        Skybox
    };

    struct CameraComponent
    {
        bool Primary = true;
        CameraProjection Projection = CameraProjection::Orthographic;

        f32 OrthographicSize = 6.0f;
        f32 OrthographicNear = -1.0f;
        f32 OrthographicFar = 1.0f;

        f32 FieldOfView = 60.0f;
        f32 PerspectiveNear = 0.1f;
        f32 PerspectiveFar = 1000.0f;

        CameraBackground Background = CameraBackground::SolidColor;
        glm::vec4 ClearColor{ 0.01f, 0.01f, 0.01f, 1.0f };

        bool UseFixedAspect = true;
        f32 FixedAspect = 16.0f / 9.0f;

        TonemapSettings Tonemap;

        static void Write(const CameraComponent& component, nlohmann::json& json);
        static void Read(CameraComponent& component, const nlohmann::json& json);
    };
}
