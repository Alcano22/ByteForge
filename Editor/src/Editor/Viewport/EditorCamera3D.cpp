#include "Editor/Viewport/EditorCamera3D.h"

#include <algorithm>
#include <cmath>

namespace ByteForge
{
    namespace
    {
        constexpr f32 FieldOfView = 1.0471976f;
        constexpr f32 NearPlane = 0.05f;
        constexpr f32 FarPlane = 5000.0f;

        constexpr f32 LookRadiansPerPixel = 0.004f;
        constexpr f32 MaxPitch = 1.5533430f;

        constexpr f32 MinDistance = 0.05f;
        constexpr f32 MaxDistance = 10000.0f;
        constexpr f32 DollyPerStep = 0.85f;

        constexpr f32 MinSpeed = 0.1f;
        constexpr f32 MaxSpeed = 1000.0f;
        constexpr f32 SpeedPerStep = 1.2f;
        constexpr f32 FastMultiplier = 4.0f;

        constexpr glm::vec3 Right{ 1.0f, 0.0f, 0.0f };
        constexpr glm::vec3 Up{ 0.0f, 1.0f, 0.0f };
        constexpr glm::vec3 Back{ 0.0f, 0.0f, 1.0f };

        const f32 TanHalfFov = std::tan(FieldOfView * 0.5f);
    }

    EditorCamera3D::EditorCamera3D()
        : m_Camera(FieldOfView, 16.0f / 9.0f, NearPlane, FarPlane)
    {
        UpdateView();
    }

    void EditorCamera3D::SetViewportSize(const glm::vec2& size)
    {
        if (size.x < 1.0f || size.y < 1.0f || size == m_ViewportSize) return;

        m_ViewportSize = size;
        m_Camera.SetAspectRatio(size.x / size.y);
    }

    void EditorCamera3D::Fly(const glm::vec2& mouseDelta, const glm::vec3& move, const f32 deltaTime, const bool fast)
    {
        const glm::vec3 position = m_Camera.GetPosition();

        m_Yaw -= mouseDelta.x * LookRadiansPerPixel;
        m_Pitch = std::clamp(m_Pitch - mouseDelta.y * LookRadiansPerPixel, -MaxPitch, MaxPitch);

        const glm::quat orientation = GetOrientation();
        const glm::vec3 forward = orientation * -Back;
        const f32 speed = m_Speed * (fast ? FastMultiplier : 1.0f) * deltaTime;

        const glm::vec3 moved = position + (orientation * Right * move.x + Up * move.y + forward * move.z) * speed;

        m_Pivot = moved + forward * m_Distance;
        UpdateView();
    }

    void EditorCamera3D::Orbit(const glm::vec2& mouseDelta)
    {
        m_Yaw -= mouseDelta.x * LookRadiansPerPixel;
        m_Pitch = std::clamp(m_Pitch - mouseDelta.y * LookRadiansPerPixel, -MaxPitch, MaxPitch);
        UpdateView();
    }

    void EditorCamera3D::Pan(const glm::vec2& pixelDelta)
    {
        const glm::quat orientation = GetOrientation();
        const f32 unitsPerPixel = GetWorldUnitsPerPixel();

        m_Pivot += (orientation * Right * -pixelDelta.x + orientation * Up * pixelDelta.y) * unitsPerPixel;
        UpdateView();
    }

    void EditorCamera3D::Dolly(const f32 steps)
    {
        m_Distance = std::clamp(m_Distance * std::pow(DollyPerStep, steps), MinDistance, MaxDistance);
        UpdateView();
    }

    void EditorCamera3D::ChangeSpeed(const f32 steps)
    {
        m_Speed = std::clamp(m_Speed * std::pow(SpeedPerStep, steps), MinSpeed, MaxSpeed);
    }

    void EditorCamera3D::Focus(const glm::vec3& target, const f32 radius)
    {
        m_Pivot = target;
        m_Distance = std::clamp(std::max(radius, 0.5f) / TanHalfFov, MinDistance, MaxDistance);
        UpdateView();
    }

    void EditorCamera3D::MatchView2D(const glm::vec2& center, const f32 halfHeight)
    {
        m_Pivot = glm::vec3(center, 0.0f);
        m_Yaw = 0.0f;
        m_Pitch = 0.0f;
        m_Distance = std::clamp(halfHeight / TanHalfFov, MinDistance, MaxDistance);
        UpdateView();
    }

    f32 EditorCamera3D::GetHalfHeightAtPivot() const { return m_Distance * TanHalfFov; }

    Ray EditorCamera3D::ViewportToRay(const glm::vec2& viewportPoint) const
    {
        return ViewportPointToRay(m_Camera, viewportPoint, m_ViewportSize);
    }

    f32 EditorCamera3D::GetWorldUnitsPerPixel() const
    {
        return 2.0f * GetHalfHeightAtPivot() / m_ViewportSize.y;
    }

    glm::quat EditorCamera3D::GetOrientation() const
    {
        return glm::angleAxis(m_Yaw, Up) * glm::angleAxis(m_Pitch, Right);
    }

    void EditorCamera3D::UpdateView()
    {
        const glm::quat orientation = GetOrientation();
        m_Camera.SetOrientation(orientation);
        m_Camera.SetPosition(m_Pivot + orientation * Back * m_Distance);
    }
}
