#pragma once

#include "Engine/Core/Core.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace ByteForge
{
    enum class AudioRolloff : u8
    {
        Logarithmic,
        Linear,
        Exponential
    };

    struct BYTEFORGE_API AudioSpatialSettings
    {
        static constexpr f32 MinRange        = 0.01f;
        static constexpr f32 MaxAngle        = 360.0f;
        static constexpr f32 MaxDopplerLevel = 5.0f;

        f32 SpatialBlend = 0.0f;
        f32 MinDistance = 1.0f;
        f32 MaxDistance = 50.0f;
        AudioRolloff Rolloff = AudioRolloff::Logarithmic;

        f32 ConeInnerAngle = 360.0f;
        f32 ConeOuterAngle = 360.0f;
        f32 ConeOuterVolume = 0.0f;

        f32 DopplerLevel = 1.0f;
        f32 Spread = 0.0f;

        bool operator==(const AudioSpatialSettings&) const = default;

        [[nodiscard]] AudioSpatialSettings Sanitized() const;
    };

    struct AudioListenerState
    {
        glm::vec3 Position{ 0.0f };
        glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
        glm::vec3 Velocity{ 0.0f };
    };

    struct AudioEmitterState
    {
        glm::vec3 Position{ 0.0f };
        glm::vec3 Forward{ 0.0f, 0.0f, -1.0f };
        glm::vec3 Velocity{ 0.0f };
    };

    struct SpatialMix
    {
        f32 Gain = 1.0f;
        f32 Pan = 0.0f;
        f32 Pitch = 1.0f;
    };

    inline constexpr f32 SpeedOfSound = 343.0f;

    [[nodiscard]] BYTEFORGE_API f32 ComputeDistanceGain(AudioRolloff rolloff, f32 minDistance,
                                                        f32 maxDistance, f32 distance);

    [[nodiscard]] BYTEFORGE_API f32 ComputeConeGain(const AudioSpatialSettings& settings, f32 angleDegrees);

    [[nodiscard]] BYTEFORGE_API SpatialMix ComputeSpatialMix(const AudioSpatialSettings& settings,
                                                             const AudioEmitterState& emitter,
                                                             const AudioListenerState& listener);
}
