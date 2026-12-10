#include <Engine/Audio/AudioSpatial.h>
#include <Engine/Scene/Components/AudioSourceComponent.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <cmath>
#include <limits>

using namespace ByteForge;
using Catch::Matchers::WithinAbs;

namespace
{
    AudioSpatialSettings Spatial3D()
    {
        AudioSpatialSettings settings;
        settings.SpatialBlend = 1.0f;
        settings.DopplerLevel = 0.0f;
        return settings;
    }
}

TEST_CASE("3D sounds fade between their min and max distance", "[audio]")
{
    CHECK(ComputeDistanceGain(AudioRolloff::Linear, 2.0f, 10.0f, 1.0f) == 1.0f);
    CHECK(ComputeDistanceGain(AudioRolloff::Linear, 2.0f, 10.0f, 6.0f) == 0.5f);
    CHECK(ComputeDistanceGain(AudioRolloff::Linear, 2.0f, 10.0f, 10.0f) == 0.0f);

    CHECK_THAT(ComputeDistanceGain(AudioRolloff::Logarithmic, 1.0f, 100.0f, 2.0f), WithinAbs(0.49 / 0.99, 1e-5));
    CHECK(ComputeDistanceGain(AudioRolloff::Exponential, 1.0f, 100.0f, 2.0f) <
          ComputeDistanceGain(AudioRolloff::Logarithmic, 1.0f, 100.0f, 2.0f));
    CHECK(ComputeDistanceGain(AudioRolloff::Logarithmic, 1.0f, 100.0f, 100.0f) == 0.0f);
}

TEST_CASE("A 2D sound ignores where it is", "[audio]")
{
    const SpatialMix mix = ComputeSpatialMix(AudioSpatialSettings{},
                                             { .Position = { 30.0f, 0.0f, 0.0f }, .Velocity = { 50.0f, 0.0f, 0.0f } },
                                             {});
    CHECK(mix.Gain == 1.0f);
    CHECK(mix.Pan == 0.0f);
    CHECK(mix.Pitch == 1.0f);
}

TEST_CASE("3D sounds pan to the side they come from", "[audio]")
{
    AudioSpatialSettings settings = Spatial3D();
    const AudioListenerState listener;

    CHECK_THAT(ComputeSpatialMix(settings, { .Position = { 5.0f, 0.0f, 0.0f } }, listener).Pan, WithinAbs(1.0, 1e-5));
    CHECK_THAT(ComputeSpatialMix(settings, { .Position = { -5.0f, 0.0f, 0.0f } }, listener).Pan, WithinAbs(-1.0, 1e-5));
    CHECK_THAT(ComputeSpatialMix(settings, { .Position = { 0.0f, 0.0f, -5.0f } }, listener).Pan, WithinAbs(0.0, 1e-5));

    AudioListenerState turned;
    turned.Rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    CHECK_THAT(ComputeSpatialMix(settings, { .Position = { 0.0f, 0.0f, -5.0f } }, turned).Pan, WithinAbs(1.0, 1e-5));

    settings.Spread = 180.0f;
    CHECK_THAT(ComputeSpatialMix(settings, { .Position = { 5.0f, 0.0f, 0.0f } }, listener).Pan, WithinAbs(0.5, 1e-5));
}

TEST_CASE("Outside its cone a sound plays at the outer volume", "[audio]")
{
    AudioSpatialSettings settings = Spatial3D();
    settings.MinDistance = 10.0f;
    settings.MaxDistance = 20.0f;
    settings.ConeInnerAngle = 60.0f;
    settings.ConeOuterAngle = 120.0f;
    settings.ConeOuterVolume = 0.25f;

    const AudioEmitterState emitter{ .Forward = { 0.0f, 0.0f, -1.0f } };
    const auto gainAt = [&](const glm::vec3& position)
    {
        AudioListenerState listener;
        listener.Position = position;
        return ComputeSpatialMix(settings, emitter, listener).Gain;
    };

    CHECK_THAT(gainAt({ 0.0f, 0.0f, -5.0f }), WithinAbs(1.0, 1e-5));
    CHECK_THAT(gainAt({ 0.0f, 0.0f, 5.0f }), WithinAbs(0.25, 1e-5));

    const f32 diagonal = 5.0f * std::sqrt(0.5f);
    CHECK_THAT(gainAt({ diagonal, 0.0f, -diagonal }), WithinAbs(0.625, 1e-4));
}

TEST_CASE("Approaching sounds rise in pitch, receding ones fall", "[audio]")
{
    AudioSpatialSettings settings = Spatial3D();
    settings.MaxDistance = 100.0f;
    settings.DopplerLevel = 1.0f;

    const AudioListenerState listener;
    const auto pitch = [&](const f32 speed)
    {
        return ComputeSpatialMix(settings, { .Position = { 0.0f, 0.0f, -10.0f }, .Velocity = { 0.0f, 0.0f, speed } },
                                 listener).Pitch;
    };

    CHECK_THAT(pitch(34.3f), WithinAbs(343.0 / 308.7, 1e-4));
    CHECK_THAT(pitch(-34.3f), WithinAbs(343.0 / 377.3, 1e-4));

    settings.DopplerLevel = 0.0f;
    CHECK(pitch(34.3f) == 1.0f);
}

TEST_CASE("Spatial settings are kept in range", "[audio]")
{
    AudioSpatialSettings settings;
    settings.SpatialBlend = 3.0f;
    settings.MinDistance = 20.0f;
    settings.MaxDistance = 5.0f;
    settings.ConeInnerAngle = 200.0f;
    settings.ConeOuterAngle = 90.0f;
    settings.ConeOuterVolume = -1.0f;
    settings.DopplerLevel = std::numeric_limits<f32>::quiet_NaN();
    settings.Spread = 500.0f;

    const AudioSpatialSettings sanitized = settings.Sanitized();
    CHECK(sanitized.SpatialBlend == 1.0f);
    CHECK(sanitized.MinDistance == 20.0f);
    CHECK(sanitized.MaxDistance > sanitized.MinDistance);
    CHECK(sanitized.ConeOuterAngle == 200.0f);
    CHECK(sanitized.ConeOuterVolume == 0.0f);
    CHECK(sanitized.DopplerLevel == AudioSpatialSettings{}.DopplerLevel);
    CHECK(sanitized.Spread == 360.0f);
}

TEST_CASE("Audio source 3D settings survive the round trip through JSON", "[audio][serializer]")
{
    AudioSourceComponent source;
    source.Spatial.SpatialBlend = 0.75f;
    source.Spatial.MinDistance = 2.0f;
    source.Spatial.MaxDistance = 30.0f;
    source.Spatial.Rolloff = AudioRolloff::Linear;
    source.Spatial.ConeInnerAngle = 45.0f;
    source.Spatial.ConeOuterAngle = 90.0f;
    source.Spatial.ConeOuterVolume = 0.3f;
    source.Spatial.DopplerLevel = 0.5f;
    source.Spatial.Spread = 90.0f;

    nlohmann::json json;
    AudioSourceComponent::Write(source, json);

    AudioSourceComponent read;
    AudioSourceComponent::Read(read, json);
    CHECK(read.Spatial == source.Spatial);

    AudioSourceComponent old;
    AudioSourceComponent::Read(old, nlohmann::json{ { "volume", 0.5f } });
    CHECK(old.Spatial == AudioSpatialSettings{});
}
