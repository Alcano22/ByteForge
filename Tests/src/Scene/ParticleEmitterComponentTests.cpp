#include <Engine/Scene/Components/ParticleEmitterComponent.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

using namespace ByteForge;

TEST_CASE("A particle emitter survives a JSON round trip", "[scene][particles]")
{
    const ParticleEmitterComponent emitter{ .System = UUID(42), .PlayOnStart = false, .Seed = 0xFFFFFFFFu };

    nlohmann::json json;
    ParticleEmitterComponent::Write(emitter, json);

    ParticleEmitterComponent read;
    ParticleEmitterComponent::Read(read, json);
    CHECK(read == emitter);
}

TEST_CASE("Missing particle emitter fields fall back to their defaults", "[scene][particles]")
{
    ParticleEmitterComponent read{ .System = UUID(7), .PlayOnStart = false, .Seed = 3 };
    ParticleEmitterComponent::Read(read, nlohmann::json::object());
    CHECK(read == ParticleEmitterComponent{});
}
