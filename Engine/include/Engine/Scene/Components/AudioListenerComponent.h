#pragma once

#include "Engine/Core/Core.h"

#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    struct AudioListenerComponent
    {
        f32 Volume = 1.0f;

        bool operator==(const AudioListenerComponent&) const = default;

        static void Write(const AudioListenerComponent& component, nlohmann::json& json);
        static void Read(AudioListenerComponent& component, const nlohmann::json& json);
    };
}
