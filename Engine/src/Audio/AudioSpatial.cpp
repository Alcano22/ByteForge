#include "Engine/Audio/AudioSpatial.h"

#include <algorithm>
#include <cmath>

namespace ByteForge
{
    namespace
    {
        constexpr f32 MinDopplerPitch      = 0.5f;
        constexpr f32 MaxDopplerPitch      = 2.0f;
        constexpr f32 MinDirectionDistance = 1e-4f;

        f32 FiniteOr(const f32 value, const f32 fallback) { return std::isfinite(value) ? value : fallback; }
    }

    AudioSpatialSettings AudioSpatialSettings::Sanitized() const
    {
        constexpr AudioSpatialSettings defaults;
        AudioSpatialSettings settings = *this;

        settings.SpatialBlend = std::clamp(FiniteOr(SpatialBlend, defaults.SpatialBlend), 0.0f, 1.0f);
        settings.MinDistance  = std::max(FiniteOr(MinDistance, defaults.MinDistance), MinRange);
        settings.MaxDistance  = std::max(FiniteOr(MaxDistance, defaults.MaxDistance), settings.MinDistance + MinRange);

        if (static_cast<u8>(Rolloff) > static_cast<u8>(AudioRolloff::Exponential))
            settings.Rolloff = defaults.Rolloff;

        settings.ConeInnerAngle  = std::clamp(FiniteOr(ConeInnerAngle, defaults.ConeInnerAngle), 0.0f, MaxAngle);
        settings.ConeOuterAngle  = std::clamp(FiniteOr(ConeOuterAngle, defaults.ConeOuterAngle),
                                              settings.ConeInnerAngle, MaxAngle);
        settings.ConeOuterVolume = std::clamp(FiniteOr(ConeOuterVolume, defaults.ConeOuterVolume), 0.0f, 1.0f);

        settings.DopplerLevel = std::clamp(FiniteOr(DopplerLevel, defaults.DopplerLevel), 0.0f, MaxDopplerLevel);
        settings.Spread       = std::clamp(FiniteOr(Spread, defaults.Spread), 0.0f, MaxAngle);
        return settings;
    }

    f32 ComputeDistanceGain(const AudioRolloff rolloff, const f32 minDistance,
                            const f32 maxDistance, const f32 distance)
    {
        if (distance <= minDistance) return 1.0f;
        if (distance >= maxDistance) return 0.0f;

        switch (rolloff)
        {
            case AudioRolloff::Linear:
                return 1.0f - (distance - minDistance) / (maxDistance - minDistance);

            case AudioRolloff::Logarithmic:
            {
                const f32 floor = minDistance / maxDistance;
                return (minDistance / distance - floor) / (1.0f - floor);
            }

            case AudioRolloff::Exponential:
            {
                const f32 floor = minDistance * minDistance / (maxDistance * maxDistance);
                const f32 gain = minDistance * minDistance / (distance * distance);
                return (gain - floor) / (1.0f - floor);
            }
        }
        return 1.0f;
    }

    f32 ComputeConeGain(const AudioSpatialSettings& settings, const f32 angleDegrees)
    {
        const f32 innerHalf = settings.ConeInnerAngle * 0.5f;
        const f32 outerHalf = std::max(settings.ConeOuterAngle, settings.ConeInnerAngle) * 0.5f;

        if (angleDegrees <= innerHalf) return 1.0f;
        if (angleDegrees >= outerHalf) return settings.ConeOuterVolume;

        const f32 t = (angleDegrees - innerHalf) / (outerHalf - innerHalf);
        return 1.0f + (settings.ConeOuterVolume - 1.0f) * t;
    }

    SpatialMix ComputeSpatialMix(const AudioSpatialSettings& settings, const AudioEmitterState& emitter,
                                 const AudioListenerState& listener)
    {
        const f32 blend = settings.SpatialBlend;
        if (blend <= 0.0f) return {};

        const glm::vec3 toListener = listener.Position - emitter.Position;
        const f32 distance = glm::length(toListener);

        f32 gain = ComputeDistanceGain(settings.Rolloff, settings.MinDistance, settings.MaxDistance, distance);
        f32 pan = 0.0f;
        f32 doppler = 1.0f;

        if (distance > MinDirectionDistance)
        {
            const glm::vec3 direction = toListener / distance;

            const f32 forwardLength = glm::length(emitter.Forward);
            if (settings.ConeOuterAngle < AudioSpatialSettings::MaxAngle && forwardLength > 1e-6f)
            {
                const f32 cosine = std::clamp(glm::dot(emitter.Forward / forwardLength, direction), -1.0f, 1.0f);
                gain *= ComputeConeGain(settings, glm::degrees(std::acos(cosine)));
            }

            const glm::vec3 local = glm::conjugate(listener.Rotation) * -direction;
            pan = std::clamp(local.x, -1.0f, 1.0f) * (1.0f - settings.Spread / AudioSpatialSettings::MaxAngle);

            if (settings.DopplerLevel > 0.0f)
            {
                constexpr f32 limit = SpeedOfSound * 0.5f;
                const f32 emitterSpeed = std::clamp(glm::dot(emitter.Velocity, direction) * settings.DopplerLevel,
                                                    -limit, limit);
                const f32 listenerSpeed = std::clamp(glm::dot(listener.Velocity, direction) * settings.DopplerLevel,
                                                     -limit, limit);
                doppler = std::clamp((SpeedOfSound - listenerSpeed) / (SpeedOfSound - emitterSpeed),
                                     MinDopplerPitch, MaxDopplerPitch);
            }
        }

        return {
            .Gain  = 1.0f + (gain - 1.0f) * blend,
            .Pan   = pan * blend,
            .Pitch = 1.0f + (doppler - 1.0f) * blend
        };
    }
}
