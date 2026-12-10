#include "Engine/Scene/Components/AudioSourceComponent.h"
#include "Engine/Core/Log.h"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <optional>
#include <string>

namespace ByteForge
{
    void AudioSourceComponent::Play() const
    {
        if (m_Sound)
            m_Sound->Play();
    }

    void AudioSourceComponent::Stop() const
    {
        if (m_Sound)
            m_Sound->Stop();
    }

    bool AudioSourceComponent::IsPlaying() const { return m_Sound && m_Sound->IsPlaying(); }

    void AudioSourceComponent::Write(const AudioSourceComponent& component, nlohmann::json& json)
    {
        json["volume"]      = component.Volume;
        json["pitch"]       = component.Pitch;
        json["loop"]        = component.Loop;
        json["playOnStart"] = component.PlayOnStart;

        if (component.Clip.IsSet())
            json["clip"] = static_cast<u64>(component.Clip);

        const AudioSpatialSettings& spatial = component.Spatial;
        json["spatialBlend"]    = spatial.SpatialBlend;
        json["minDistance"]     = spatial.MinDistance;
        json["maxDistance"]     = spatial.MaxDistance;
        json["rolloff"]         = std::string(magic_enum::enum_name(spatial.Rolloff));
        json["coneInnerAngle"]  = spatial.ConeInnerAngle;
        json["coneOuterAngle"]  = spatial.ConeOuterAngle;
        json["coneOuterVolume"] = spatial.ConeOuterVolume;
        json["dopplerLevel"]    = spatial.DopplerLevel;
        json["spread"]          = spatial.Spread;
    }

    void AudioSourceComponent::Read(AudioSourceComponent& component, const nlohmann::json& json)
    {
        component.Clip        = UUID(json.value("clip", u64{ 0 }));
        component.Volume      = json.value("volume", 1.0f);
        component.Pitch       = json.value("pitch", 1.0f);
        component.Loop        = json.value("loop", false);
        component.PlayOnStart = json.value("playOnStart", true);

        AudioSpatialSettings spatial;
        spatial.SpatialBlend    = json.value("spatialBlend", spatial.SpatialBlend);
        spatial.MinDistance     = json.value("minDistance", spatial.MinDistance);
        spatial.MaxDistance     = json.value("maxDistance", spatial.MaxDistance);
        spatial.ConeInnerAngle  = json.value("coneInnerAngle", spatial.ConeInnerAngle);
        spatial.ConeOuterAngle  = json.value("coneOuterAngle", spatial.ConeOuterAngle);
        spatial.ConeOuterVolume = json.value("coneOuterVolume", spatial.ConeOuterVolume);
        spatial.DopplerLevel    = json.value("dopplerLevel", spatial.DopplerLevel);
        spatial.Spread          = json.value("spread", spatial.Spread);

        if (const auto rolloff = json.find("rolloff"); rolloff != json.end() && rolloff->is_string())
        {
            const std::string name = rolloff->get<std::string>();
            if (const std::optional<AudioRolloff> parsed = magic_enum::enum_cast<AudioRolloff>(name))
                spatial.Rolloff = *parsed;
            else
                CORE_WARN("AudioSource: unknown rolloff '{}', using {}", name, magic_enum::enum_name(spatial.Rolloff));
        }

        component.Spatial = spatial.Sanitized();
    }
}
