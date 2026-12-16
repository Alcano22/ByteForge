#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"

#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    struct BYTEFORGE_API ParticleEmitterComponent
    {
        UUID System{ 0 };
        bool PlayOnStart = true;
        u32 Seed = 0;
        i32 SortingLayer = 0;

        bool operator==(const ParticleEmitterComponent&) const = default;

        static void Write(const ParticleEmitterComponent& component, nlohmann::json& json);
        static void Read(ParticleEmitterComponent& component, const nlohmann::json& json);
    };
}
