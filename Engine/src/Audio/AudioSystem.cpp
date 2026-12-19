#include "Engine/Audio/AudioSystem.h"
#include "Engine/Core/Log.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scripting/ScriptField.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <variant>

namespace ByteForge
{
    namespace
    {
        constexpr f32 MaxTrackedSpeed = 100.0f;

        constexpr AudioSpatialSettings PointSoundSettings{ .SpatialBlend = 1.0f };

        glm::vec3 TrackVelocity(const glm::vec3& position, std::optional<glm::vec3>& last, const f32 deltaTime)
        {
            glm::vec3 velocity(0.0f);
            if (last && deltaTime > 0.0f)
            {
                velocity = (position - *last) / deltaTime;
                if (glm::length(velocity) > MaxTrackedSpeed)
                    velocity = glm::vec3(0.0f);
            }

            last = position;
            return velocity;
        }

        void ApplyMix(const Sound& sound, const f32 volume, const f32 pitch, const SpatialMix& mix)
        {
            sound.SetVolume(volume * mix.Gain);
            sound.SetPitch(pitch * mix.Pitch);
            sound.SetPan(mix.Pan);
        }
    }

    AudioSystem::AudioSystem(Scene& scene)
        : m_Scene(scene) {}

    void AudioSystem::Start()
    {
        AudioEngine& engine = AudioEngine::Get();

        m_Scene.Each<ScriptComponent>([&engine](const Entity, const ScriptComponent& component)
        {
            for (const ScriptEntry& script : component.Scripts)
            {
                for (const auto& [name, value] : script.Fields)
                {
                    const auto* asset = std::get_if<AssetRef>(&value);
                    if (asset == nullptr || asset->Type != AssetType::AudioClip || !asset->IsSet()) continue;

                    AssetMetadata metadata;
                    if (!AssetRegistry::TryGetMetadata(asset->Handle, metadata)) continue;

                    const auto* settings = metadata.GetSettings<AudioClipSettings>();
                    if (settings != nullptr && settings->Stream) continue;

                    engine.Preload(AssetRegistry::Resolve(asset->Handle));
                }
            }
        });
    }

    void AudioSystem::Stop()
    {
        m_Scene.Each<AudioSourceComponent>([](const Entity, AudioSourceComponent& source)
        {
            source.m_Sound.reset();
            source.m_LoadedClip = UUID(0);
            source.m_LastPosition.reset();
        });

        m_PointSounds.clear();
        m_LastListenerPosition.reset();
        m_ListenerWarningShown = false;

        AudioEngine& engine = AudioEngine::Get();
        engine.StopAll(AudioBus::Game);
        engine.SetBusVolume(AudioBus::Game, 1.0f);
        engine.ClearCache();
    }

    void AudioSystem::Update(const f32 deltaTime)
    {
        UpdateListener(deltaTime);

        m_Scene.Each<AudioSourceComponent>([this, deltaTime](const Entity entity, AudioSourceComponent& source)
        {
            UpdateSource(entity, source, deltaTime);
        });

        UpdatePointSounds();
    }

    void AudioSystem::PlayClipAtPoint(const UUID clip, const glm::vec3& position, const f32 volume)
    {
        AssetMetadata metadata;
        if (!clip.IsSet() || !AssetRegistry::TryGetMetadata(clip, metadata) || metadata.Type != AssetType::AudioClip)
        {
            CORE_WARN("Audio: {} is not a known audio clip", static_cast<u64>(clip));
            return;
        }

        AudioEngine& engine = AudioEngine::Get();
        const fs::path file = AssetRegistry::Resolve(clip);

        engine.Preload(file);
        Scope<Sound> sound = engine.CreateSound(file, AudioClipSettings{});
        if (!sound) return;

        const f32 clamped = std::isfinite(volume) ? std::max(volume, 0.0f) : 1.0f;
        ApplyMix(*sound, clamped, 1.0f, ComputeSpatialMix(PointSoundSettings, { .Position = position }, m_Listener));
        sound->Play();

        m_PointSounds.push_back({ .Playing = std::move(sound), .Position = position, .Volume = clamped });
    }

    void AudioSystem::Suspend(AudioSourceComponent& source)
    {
        source.Stop();
        source.m_Suspended = true;
        source.m_LastPosition.reset();
    }

    void AudioSystem::UpdateListener(const f32 deltaTime)
    {
        Entity listener;
        f32 volume = 1.0f;
        usize count = 0;

        m_Scene.Each<AudioListenerComponent>([&](const Entity entity, const AudioListenerComponent& component)
        {
            if (!entity.IsActiveInHierarchy() || count++ > 0) return;
            listener = entity;
            volume = component.Volume;
        });

        if (count > 1 && !m_ListenerWarningShown)
        {
            CORE_WARN("Audio: {} audio listeners in the scene, only '{}' is used", count, listener.GetTag());
            m_ListenerWarningShown = true;
        }

        if (!listener.IsValid())
            listener = m_Scene.GetPrimaryCamera();

        AudioEngine::Get().SetBusVolume(AudioBus::Game, volume);

        m_Listener = {};
        if (listener.IsValid())
        {
            const TransformComponent world = listener.GetWorldTransform();
            m_Listener.Position = world.Position;
            m_Listener.Rotation = glm::normalize(world.Rotation);
        }
        m_Listener.Velocity = TrackVelocity(m_Listener.Position, m_LastListenerPosition, deltaTime);
    }

    void AudioSystem::UpdateSource(const Entity entity, AudioSourceComponent& source, const f32 deltaTime) const
    {
        const bool loaded = source.m_LoadedClip != source.Clip && Reload(source);
        if (!entity.IsActiveInHierarchy())
        {
            Suspend(source);
            return;
        }
        const bool resumed = std::exchange(source.m_Suspended, false);

        const TransformComponent world = entity.GetWorldTransform();
        const AudioEmitterState emitter{
            .Position = world.Position,
            .Forward  = glm::normalize(world.Rotation) * glm::vec3(0.0f, 0.0f, -1.0f),
            .Velocity = TrackVelocity(world.Position, source.m_LastPosition, deltaTime)
        };
        const SpatialMix mix = ComputeSpatialMix(source.Spatial.Sanitized(), emitter, m_Listener);

        if (!source.m_Sound) return;

        ApplyMix(*source.m_Sound, source.Volume, source.Pitch, mix);
        source.m_Sound->SetLooping(source.Loop);

        if ((loaded || resumed) && source.PlayOnStart)
            source.m_Sound->Play();
    }

    void AudioSystem::UpdatePointSounds()
    {
        std::erase_if(m_PointSounds, [this](const PointSound& point)
        {
            if (point.Playing->IsAtEnd())
                return true;

            ApplyMix(*point.Playing, point.Volume, 1.0f,
                     ComputeSpatialMix(PointSoundSettings, { .Position = point.Position }, m_Listener));
            return false;
        });
    }

    bool AudioSystem::Reload(AudioSourceComponent& source)
    {
        source.m_Sound.reset();
        source.m_LoadedClip = source.Clip;

        if (!source.Clip.IsSet()) return false;

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(source.Clip, metadata) || metadata.Type != AssetType::AudioClip)
        {
            CORE_WARN("AudioSource: {} is not a known audio clip", static_cast<u64>(source.Clip));
            return false;
        }

        const AudioClipSettings* stored = metadata.GetSettings<AudioClipSettings>();
        source.m_Sound = AudioEngine::Get().CreateSound(AssetRegistry::Resolve(source.Clip),
                                                        stored != nullptr ? *stored : AudioClipSettings{});
        return source.m_Sound != nullptr;
    }
}
