#pragma once

#include <Engine/Core/Core.h>
#include <Engine/Scene/UUID.h>
#include <Engine/Scene/Entity.h>

namespace ByteForge
{
    class Scene;

    class ParticleSystemPreview
    {
    public:
        void Update(Scene* scene, Entity selected, bool editing, f32 dt);

        [[nodiscard]] bool IsPreviewing(Entity entity) const;
        [[nodiscard]] bool IsRunning() const { return !m_Paused && !m_Stopped; }
        [[nodiscard]] bool IsStopped() const { return m_Stopped; }
        [[nodiscard]] f32 GetTime() const { return m_Time; }

        void TogglePause();
        void Restart();
        void Stop();

    private:
        [[nodiscard]] Entity GetTarget() const;

    private:
        Scene* m_Scene = nullptr;
        UUID m_Target{ 0 };
        bool m_Paused = false;
        bool m_Stopped = false;
        f32 m_Time = 0.0f;
    };
}
