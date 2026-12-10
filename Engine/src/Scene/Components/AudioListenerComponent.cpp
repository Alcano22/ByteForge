#include "Engine/Scene/Components/AudioListenerComponent.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace ByteForge
{
    void AudioListenerComponent::Write(const AudioListenerComponent& component, nlohmann::json& json)
    {
        json["volume"] = component.Volume;
    }

    void AudioListenerComponent::Read(AudioListenerComponent& component, const nlohmann::json& json)
    {
        const f32 volume = json.value("volume", 1.0f);
        component.Volume = std::isfinite(volume) ? std::max(volume, 0.0f) : 1.0f;
    }
}
