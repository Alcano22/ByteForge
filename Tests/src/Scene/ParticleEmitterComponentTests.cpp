#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneParticles.h>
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

TEST_CASE("Emitters added later play on start, but only once", "[scene][particles]")
{
    Scene scene;
    SceneParticles& particles = scene.GetParticles();
    particles.PlayNewEmitters();

    const auto spawn = [&scene](const bool playOnStart)
    {
        const Entity entity = scene.CreateEntity("Emitter");
        entity.AddComponent<ParticleEmitterComponent>(
            ParticleEmitterComponent{ .System = UUID(42), .PlayOnStart = playOnStart });
        return entity;
    };

    const Entity automatic = spawn(true);
    const Entity manual = spawn(false);
    const Entity stopped = spawn(true);
    particles.Stop(stopped);

    particles.PlayNewEmitters();
    CHECK(particles.IsPlaying(automatic));
    CHECK_FALSE(particles.IsPlaying(manual));
    CHECK_FALSE(particles.IsPlaying(stopped));

    particles.Stop(automatic);
    particles.PlayNewEmitters();
    CHECK_FALSE(particles.IsPlaying(automatic));
}
