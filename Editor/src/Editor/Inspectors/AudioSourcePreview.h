#pragma once

#include <Engine/Audio/AudioEngine.h>
#include <Engine/Scene/UUID.h>
#include <Engine/Scene/Entity.h>

namespace ByteForge
{
    struct AudioSourceComponent;

    class AudioSourcePreview
    {
    public:
        void Play(Entity entity, const AudioSourceComponent& source);
        void Stop();

        [[nodiscard]] bool IsPlaying(Entity entity) const;

        void Update(Entity selected);

    private:
        Scope<Sound> m_Sound;
        UUID m_Entity{ 0 };
        UUID m_Clip{ 0 };
    };
}
