#pragma once

#include <Engine/Renderer/PerspectiveCamera.h>
#include <Engine/Scene/SceneCamera.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace ByteForge
{
    class EditorCamera3D
    {
    public:
        EditorCamera3D();

        void SetViewportSize(const glm::vec2& size);

        void Fly(const glm::vec2& mouseDelta, const glm::vec3& move, f32 deltaTime, bool fast);
        void Orbit(const glm::vec2& mouseDelta);
        void Pan(const glm::vec2& pixelDelta);
        void Dolly(f32 steps);
        void ChangeSpeed(f32 steps);

        void Focus(const glm::vec3& target, f32 radius);

        void MatchView2D(const glm::vec2& center, f32 halfHeight);
        [[nodiscard]] f32 GetHalfHeightAtPivot() const;

        [[nodiscard]] Ray ViewportToRay(const glm::vec2& viewportPoint) const;
        [[nodiscard]] f32 GetWorldUnitsPerPixel() const;

        [[nodiscard]] const glm::vec3& GetPivot() const { return m_Pivot; }
        [[nodiscard]] f32 GetSpeed() const { return m_Speed; }
        [[nodiscard]] const Camera& GetCamera() const { return m_Camera; }

    private:
        [[nodiscard]] glm::quat GetOrientation() const;
        void UpdateView();

    private:
        PerspectiveCamera m_Camera;
        glm::vec2 m_ViewportSize{ 1.0f, 1.0f };

        glm::vec3 m_Pivot{ 0.0f };
        f32 m_Distance = 10.0f;
        f32 m_Yaw = 0.0f;
        f32 m_Pitch = 0.0f;
        f32 m_Speed = 5.0f;
    };
}
