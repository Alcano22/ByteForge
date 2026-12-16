#include "Engine/Scene/Components/ParticleEmitterComponent.h"

#include <nlohmann/json.hpp>

namespace ByteForge
{
    void ParticleEmitterComponent::Write(const ParticleEmitterComponent& component, nlohmann::json& json)
    {
        json["system"]       = static_cast<u64>(component.System);
        json["playOnStart"]  = component.PlayOnStart;
        json["seed"]         = component.Seed;
        json["sortingLayer"] = component.SortingLayer;
    }

    void ParticleEmitterComponent::Read(ParticleEmitterComponent& component, const nlohmann::json& json)
    {
        constexpr ParticleEmitterComponent defaults;

        component.System       = UUID(json.value("system", u64{ 0 }));
        component.PlayOnStart  = json.value("playOnStart", defaults.PlayOnStart);
        component.Seed         = json.value("seed", defaults.Seed);
        component.SortingLayer = json.value("sortingLayer", defaults.SortingLayer);
    }
}
