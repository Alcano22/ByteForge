#include "Editor/Inspectors/AudioSourcePreview.h"

#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Scene/Components.h>

namespace ByteForge
{
    namespace
    {
        void Apply(const Sound& sound, const AudioSourceComponent& source)
        {
            sound.SetVolume(source.Volume);
            sound.SetPitch(source.Pitch);
            sound.SetLooping(source.Loop);
        }
    }

    void AudioSourcePreview::Play(const Entity entity, const AudioSourceComponent& source)
    {
        Stop();

        AssetMetadata metadata;
        if (!source.Clip.IsSet() || !AssetRegistry::TryGetMetadata(source.Clip, metadata) ||
            metadata.Type != AssetType::AudioClip) return;

        const AudioClipSettings* stored = metadata.GetSettings<AudioClipSettings>();
        m_Sound = AudioEngine::Get().CreateSound(AssetRegistry::Resolve(source.Clip),
                                                 stored != nullptr ? *stored : AudioClipSettings{}, AudioBus::Editor);
        if (!m_Sound) return;

        m_Entity = entity.GetUUID();
        m_Clip = source.Clip;
        Apply(*m_Sound, source);
        m_Sound->Play();
    }

    void AudioSourcePreview::Stop()
    {
        m_Sound.reset();
        m_Entity = UUID(0);
        m_Clip = UUID(0);
    }

    bool AudioSourcePreview::IsPlaying(const Entity entity) const
    {
        return m_Sound && entity.IsValid() && entity.GetUUID() == m_Entity && m_Sound->IsPlaying();
    }

    void AudioSourcePreview::Update(const Entity selected)
    {
        if (!m_Sound) return;

        const auto* source = selected.IsValid() && selected.GetUUID() == m_Entity
                           ? selected.TryGetComponent<AudioSourceComponent>() : nullptr;
        if (source == nullptr || source->Clip != m_Clip || !m_Sound->IsPlaying())
        {
            Stop();
            return;
        }

        Apply(*m_Sound, *source);
    }
}
