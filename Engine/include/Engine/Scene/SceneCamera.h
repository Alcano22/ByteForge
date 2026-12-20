#pragma once

#include "Engine/Renderer/OrthographicCamera.h"
#include "Engine/Renderer/PerspectiveCamera.h"
#include "Engine/Scene/Components.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

namespace ByteForge
{
    class SceneCamera : public Camera
    {
    public:
        static constexpr f32 MinFieldOfView = 1.0f;
        static constexpr f32 MaxFieldOfView = 179.0f;
        static constexpr f32 MinNearPlane = 0.001f;

        SceneCamera(const CameraComponent& settings, const TransformComponent& transform, const f32 aspectRatio)
        {
            const f32 aspect = aspectRatio > 0.0f && std::isfinite(aspectRatio) ? aspectRatio : 1.0f;

            if (settings.Projection == CameraProjection::Perspective)
            {
                const f32 fieldOfView = glm::radians(std::clamp(settings.FieldOfView, MinFieldOfView, MaxFieldOfView));
                const f32 nearPlane = std::max(settings.PerspectiveNear, MinNearPlane);
                const f32 farPlane = std::max(settings.PerspectiveFar, nearPlane * 2.0f);
                m_ProjectionMatrix = PerspectiveCamera(fieldOfView, aspect, nearPlane, farPlane).GetProjection();
            } else
            {
                m_ProjectionMatrix = OrthographicCamera(settings.OrthographicSize, aspect, settings.OrthographicNear,
                                                        settings.OrthographicFar).GetProjection();
            }

            SetOrientation(transform.Rotation);
            SetPosition(transform.Position);
        }
    };

    [[nodiscard]] inline SceneCamera MakeSceneCamera(const CameraComponent& settings,
                                                     const TransformComponent& transform, const f32 aspectRatio)
    {
        return SceneCamera(settings, transform, aspectRatio);
    }

    struct Ray
    {
        glm::vec3 Origin{ 0.0f };
        glm::vec3 Direction{ 0.0f, 0.0f, -1.0f };
    };

    [[nodiscard]] inline Ray NdcPointToRay(const Camera& camera, const glm::vec2& ndc)
    {
        const glm::mat4 inverse = glm::inverse(camera.GetViewProjection());
        const auto unproject = [&inverse, &ndc](const f32 depth)
        {
            const glm::vec4 point = inverse * glm::vec4(ndc, depth, 1.0f);
            return glm::vec3(point) / point.w;
        };

        const glm::vec3 nearPoint = unproject(0.0f);
        return { nearPoint, glm::normalize(unproject(1.0f) - nearPoint) };
    }

    [[nodiscard]] inline Ray ViewportPointToRay(const Camera& camera, const glm::vec2& viewportPoint,
                                                const glm::vec2& viewportSize)
    {
        return NdcPointToRay(camera, viewportPoint / viewportSize * 2.0f - 1.0f);
    }

    [[nodiscard]] inline std::optional<glm::vec3> IntersectPlaneZ(const Ray& ray, const f32 planeZ,
                                                                  const bool forwardOnly)
    {
        if (std::abs(ray.Direction.z) < 1e-6f)
            return std::nullopt;

        const f32 distance = (planeZ - ray.Origin.z) / ray.Direction.z;
        if (forwardOnly && distance < 0.0f)
            return std::nullopt;

        return ray.Origin + ray.Direction * distance;
    }

    [[nodiscard]] inline glm::vec2 ViewportPointToWorld(const Camera& camera, const glm::vec2& viewportPoint,
                                                        const glm::vec2& viewportSize, const f32 planeZ = 0.0f)
    {
        const Ray ray = ViewportPointToRay(camera, viewportPoint, viewportSize);
        return glm::vec2(IntersectPlaneZ(ray, planeZ, camera.IsPerspective()).value_or(ray.Origin));
    }

    [[nodiscard]] inline glm::vec3 WorldToViewportPoint(const Camera& camera, const glm::vec3& world,
                                                        const glm::vec2& viewportSize)
    {
        constexpr f32 MinDepth = 1e-6f;

        const glm::vec4 clip = camera.GetViewProjection() * glm::vec4(world, 1.0f);
        const glm::vec2 ndc = glm::vec2(clip) / (std::abs(clip.w) > MinDepth ? clip.w : MinDepth);
        return glm::vec3((ndc + 1.0f) * 0.5f * viewportSize, clip.w);
    }
}
