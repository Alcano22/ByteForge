#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Audio/AudioEngine.h"
#include "Engine/Audio/AudioSpatial.h"

#include <glm/glm.hpp>

#include <optional>
#include <vector>

namespace ByteForge
{
    class Entity;
    class Scene;
    struct AudioSourceComponent;

    class AudioSystem : NonCopyable
    {
    public:
        explicit AudioSystem(Scene& scene);

        void Start();
        void Stop();

        void Update(f32 deltaTime);

        void PlayClipAtPoint(UUID clip, const glm::vec3& position, f32 volume);

        static void Suspend(AudioSourceComponent& source);

    private:
        void UpdateListener(f32 deltaTime);
        void UpdateSource(Entity entity, AudioSourceComponent& source, f32 deltaTime) const;
        void UpdatePointSounds();

        static bool Reload(AudioSourceComponent& source);

    private:
        struct PointSound
        {
            Scope<Sound> Playing;
            glm::vec3 Position{ 0.0f };
            f32 Volume = 1.0f;
        };

        Scene& m_Scene;

        AudioListenerState m_Listener;
        std::optional<glm::vec3> m_LastListenerPosition;
        bool m_ListenerWarningShown = false;

        std::vector<PointSound> m_PointSounds;
    };
}
