#include "Scripting/API/AudioAPI.h"

#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Audio/AudioEngine.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneRuntime.h"
#include "Engine/Scripting/API/ScriptAPI.h"

#include <algorithm>
#include <cmath>

namespace ByteForge
{
    namespace Detail
    {
        inline constexpr auto AudioRolloffValues = ReflectScriptEnumValues<AudioRolloff>();
    }

    template<>
    struct ScriptEnumOf<AudioRolloff>
    {
        static constexpr ScriptEnum Value{ "Audio Rolloff", Detail::AudioRolloffValues };
    };

    namespace
    {
        AudioSourceComponent& RequireSource(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<AudioSourceComponent>(entity);
        }

        f32 RequireFinite(const f32 value)
        {
            if (!std::isfinite(value))
                throw ScriptError("Audio values must be finite numbers");

            return value;
        }

        void RequireClip(const AudioClipHandle clip, const char* function)
        {
            AssetMetadata metadata;
            if (!clip.IsSet() || !AssetRegistry::TryGetMetadata(clip.Handle, metadata))
                throw ScriptError("{} needs an existing audio clip", function);
        }

        bool AudioSourceExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<AudioSourceComponent>();
        }

        void AudioSourcePlay(const ScriptCallContext& context, const EntityRef entity)
        {
            RequireSource(context, entity).Play();
        }

        void AudioSourceStop(const ScriptCallContext& context, const EntityRef entity)
        {
            RequireSource(context, entity).Stop();
        }

        bool AudioSourceIsPlaying(const ScriptCallContext& context, const EntityRef entity)
        {
            return RequireSource(context, entity).IsPlaying();
        }

        f32 AudioSourceGetVolume(const ScriptCallContext& context, const EntityRef entity)
        {
            return RequireSource(context, entity).Volume;
        }

        void AudioSourceSetVolume(const ScriptCallContext& context, const EntityRef entity, const f32 volume)
        {
            RequireSource(context, entity).Volume = std::max(RequireFinite(volume), 0.0f);
        }

        f32 AudioSourceGetPitch(const ScriptCallContext& context, const EntityRef entity)
        {
            return RequireSource(context, entity).Pitch;
        }

        void AudioSourceSetPitch(const ScriptCallContext& context, const EntityRef entity, const f32 pitch)
        {
            RequireSource(context, entity).Pitch = std::max(RequireFinite(pitch), 0.01f);
        }

        bool AudioSourceGetLoop(const ScriptCallContext& context, const EntityRef entity)
        {
            return RequireSource(context, entity).Loop;
        }

        void AudioSourceSetLoop(const ScriptCallContext& context, const EntityRef entity, const bool loop)
        {
            RequireSource(context, entity).Loop = loop;
        }

        template<f32 AudioSpatialSettings::*Member>
        f32 AudioSourceGetSpatial(const ScriptCallContext& context, const EntityRef entity)
        {
            return RequireSource(context, entity).Spatial.*Member;
        }

        template<f32 AudioSpatialSettings::*Member>
        void AudioSourceSetSpatial(const ScriptCallContext& context, const EntityRef entity, const f32 value)
        {
            AudioSpatialSettings& spatial = RequireSource(context, entity).Spatial;
            spatial.*Member = RequireFinite(value);
            spatial = spatial.Sanitized();
        }

        AudioRolloff AudioSourceGetRolloff(const ScriptCallContext& context, const EntityRef entity)
        {
            return RequireSource(context, entity).Spatial.Rolloff;
        }

        void AudioSourceSetRolloff(const ScriptCallContext& context, const EntityRef entity, const AudioRolloff rolloff)
        {
            AudioSpatialSettings& spatial = RequireSource(context, entity).Spatial;
            spatial.Rolloff = rolloff;
            spatial = spatial.Sanitized();
        }

        void AudioPlayOneShot(const ScriptCallContext&, const AudioClipHandle clip)
        {
            RequireClip(clip, "Audio.PlayOneShot");
            AudioEngine::Get().PlayOneShot(AssetRegistry::Resolve(clip.Handle), AudioBus::Game);
        }

        void AudioPlayClipAtPoint(const ScriptCallContext& context, const AudioClipHandle clip,
                                  const glm::vec3& position, const f32 volume)
        {
            RequireClip(clip, "Audio.PlayClipAtPoint");

            SceneRuntime* runtime = context.ActiveScene != nullptr ? context.ActiveScene->GetRuntime() : nullptr;
            if (runtime == nullptr)
                throw ScriptError("Audio.PlayClipAtPoint needs a running scene");

            runtime->PlayClipAtPoint(clip.Handle, position, std::max(RequireFinite(volume), 0.0f));
        }
    }

    void RegisterAudioAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;
        using Spatial = AudioSpatialSettings;

        api.Register<&AudioSourceExists>("AudioSource.Exists", "Has Audio Source", Pure, { "Entity" });
        api.Register<&AudioSourcePlay>("AudioSource.Play", "Play", Impure, { "Entity" });
        api.Register<&AudioSourceStop>("AudioSource.Stop", "Stop", Impure, { "Entity" });
        api.Register<&AudioSourceIsPlaying>("AudioSource.IsPlaying", "Is Playing", Pure, { "Entity" });

        api.Register<&AudioSourceGetVolume>("AudioSource.GetVolume", "Get Audio Volume", Pure, { "Entity" });
        api.Register<&AudioSourceSetVolume>("AudioSource.SetVolume", "Set Audio Volume", Impure, { "Entity", "Volume" });
        api.Register<&AudioSourceGetPitch>("AudioSource.GetPitch", "Get Audio Pitch", Pure, { "Entity" });
        api.Register<&AudioSourceSetPitch>("AudioSource.SetPitch", "Set Audio Pitch", Impure, { "Entity", "Pitch" });
        api.Register<&AudioSourceGetLoop>("AudioSource.GetLoop", "Get Audio Loop", Pure, { "Entity" });
        api.Register<&AudioSourceSetLoop>("AudioSource.SetLoop", "Set Audio Loop", Impure, { "Entity", "Loop" });

        api.Register<&AudioSourceGetSpatial<&Spatial::SpatialBlend>>("AudioSource.GetSpatialBlend", "Get Spatial Blend", Pure, { "Entity" });
        api.Register<&AudioSourceSetSpatial<&Spatial::SpatialBlend>>("AudioSource.SetSpatialBlend", "Set Spatial Blend", Impure, { "Entity", "Blend" });
        api.Register<&AudioSourceGetSpatial<&Spatial::MinDistance>>("AudioSource.GetMinDistance", "Get Audio Min Distance", Pure, { "Entity" });
        api.Register<&AudioSourceSetSpatial<&Spatial::MinDistance>>("AudioSource.SetMinDistance", "Set Audio Min Distance", Impure, { "Entity", "Distance" });
        api.Register<&AudioSourceGetSpatial<&Spatial::MaxDistance>>("AudioSource.GetMaxDistance", "Get Audio Max Distance", Pure, { "Entity" });
        api.Register<&AudioSourceSetSpatial<&Spatial::MaxDistance>>("AudioSource.SetMaxDistance", "Set Audio Max Distance", Impure, { "Entity", "Distance" });
        api.Register<&AudioSourceGetRolloff>("AudioSource.GetRolloff", "Get Audio Rolloff", Pure, { "Entity" });
        api.Register<&AudioSourceSetRolloff>("AudioSource.SetRolloff", "Set Audio Rolloff", Impure, { "Entity", "Rolloff" });
        api.Register<&AudioSourceGetSpatial<&Spatial::DopplerLevel>>("AudioSource.GetDopplerLevel", "Get Doppler Level", Pure, { "Entity" });
        api.Register<&AudioSourceSetSpatial<&Spatial::DopplerLevel>>("AudioSource.SetDopplerLevel", "Set Doppler Level", Impure, { "Entity", "Level" });
        api.Register<&AudioSourceGetSpatial<&Spatial::Spread>>("AudioSource.GetSpread", "Get Audio Spread", Pure, { "Entity" });
        api.Register<&AudioSourceSetSpatial<&Spatial::Spread>>("AudioSource.SetSpread", "Set Audio Spread", Impure, { "Entity", "Degrees" });
        api.Register<&AudioSourceGetSpatial<&Spatial::ConeInnerAngle>>("AudioSource.GetConeInnerAngle", "Get Audio Cone Inner Angle", Pure, { "Entity" });
        api.Register<&AudioSourceSetSpatial<&Spatial::ConeInnerAngle>>("AudioSource.SetConeInnerAngle", "Set Audio Cone Inner Angle", Impure, { "Entity", "Degrees" });
        api.Register<&AudioSourceGetSpatial<&Spatial::ConeOuterAngle>>("AudioSource.GetConeOuterAngle", "Get Audio Cone Outer Angle", Pure, { "Entity" });
        api.Register<&AudioSourceSetSpatial<&Spatial::ConeOuterAngle>>("AudioSource.SetConeOuterAngle", "Set Audio Cone Outer Angle", Impure, { "Entity", "Degrees" });
        api.Register<&AudioSourceGetSpatial<&Spatial::ConeOuterVolume>>("AudioSource.GetConeOuterVolume", "Get Audio Cone Outer Volume", Pure, { "Entity" });
        api.Register<&AudioSourceSetSpatial<&Spatial::ConeOuterVolume>>("AudioSource.SetConeOuterVolume", "Set Audio Cone Outer Volume", Impure, { "Entity", "Volume" });

        api.Register<&AudioPlayOneShot>("Audio.PlayOneShot", "Play One Shot", Impure, { "Clip" });
        api.Register<&AudioPlayClipAtPoint>("Audio.PlayClipAtPoint", "Play Clip At Point", Impure, { "Clip", "Position", "Volume" });
    }
}
