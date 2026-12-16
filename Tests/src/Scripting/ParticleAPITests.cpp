#include "Scripting/ScriptTestHelpers.h"
#include "TestUtilities.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/ParticleSystem.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneParticles.h>

#include <catch2/catch_test_macros.hpp>

#include <string_view>
#include <vector>

using namespace ByteForge;
using namespace ByteForge::Tests;

namespace
{
    class ParticleAPIFixture
    {
    public:
        ParticleAPIFixture()
        {
            fs::create_directories(m_Directory / "assets");
            AssetRegistry::Init(m_Directory / "assets");

            const Result<UUID> fire = AssetManager::Create<ParticleSystemAsset>("Fire.bfparticle");
            RequireSuccess(fire);
            m_Fire = *fire;

            const Result<UUID> smoke = AssetManager::Create<ParticleSystemAsset>("Smoke.bfparticle");
            RequireSuccess(smoke);
            m_Smoke = *smoke;

            m_Entity = m_Scene.CreateEntity("Torch");
            m_Entity.AddComponent<ParticleEmitterComponent>().System = m_Fire;
        }

        ~ParticleAPIFixture()
        {
            AssetManager::Clear();
            AssetRegistry::Clear();
        }

        ParticleAPIFixture(const ParticleAPIFixture&) = delete;
        ParticleAPIFixture& operator=(const ParticleAPIFixture&) = delete;

    protected:
        std::optional<ScriptValue> Call(const std::string_view id, const std::vector<ScriptValue>& arguments = {})
        {
            std::vector<ScriptValue> withEntity{ Torch() };
            withEntity.insert(withEntity.end(), arguments.begin(), arguments.end());
            return CallScript(Context(), id, withEntity);
        }

        bool Ask(const std::string_view id)
        {
            return CallScriptAs<bool>(Context(), id, { Torch() });
        }

        [[nodiscard]] ScriptCallContext Context() { return ScriptCallContext{ .ActiveScene = &m_Scene }; }
        [[nodiscard]] EntityRef Torch() const { return EntityRef{ .Id = m_Entity.GetUUID() }; }

        TemporaryDirectory m_Directory;
        Scene m_Scene;
        Entity m_Entity;
        UUID m_Fire{ 0 };
        UUID m_Smoke{ 0 };
    };
}

TEST_CASE_METHOD(ParticleAPIFixture, "Particle emitters play, stop emitting and stop from scripts",
                 "[scripting][particles]")
{
    CHECK_FALSE(Ask("ParticleEmitter.IsPlaying"));

    Call("ParticleEmitter.Play");
    CHECK(Ask("ParticleEmitter.IsPlaying"));
    CHECK(Ask("ParticleEmitter.IsEmitting"));

    Call("ParticleEmitter.StopEmitting");
    CHECK(Ask("ParticleEmitter.IsPlaying"));
    CHECK_FALSE(Ask("ParticleEmitter.IsEmitting"));

    Call("ParticleEmitter.Stop");
    CHECK_FALSE(Ask("ParticleEmitter.IsPlaying"));
}

TEST_CASE_METHOD(ParticleAPIFixture, "Playing an emitter without a system is a script error", "[scripting][particles]")
{
    m_Entity.GetComponent<ParticleEmitterComponent>().System = UUID(0);
    CHECK_THROWS_AS(Call("ParticleEmitter.Play"), ScriptError);
}

TEST_CASE_METHOD(ParticleAPIFixture, "Swapping the system keeps a playing emitter playing", "[scripting][particles]")
{
    Call("ParticleEmitter.Play");
    Call("ParticleEmitter.SetSystem", { AssetRef{ AssetType::ParticleSystem, m_Smoke } });

    CHECK(m_Entity.GetComponent<ParticleEmitterComponent>().System == m_Smoke);
    CHECK(Ask("ParticleEmitter.IsPlaying"));
    CHECK(CallScriptAs<AssetRef>(Context(), "ParticleEmitter.GetSystem", { Torch() }) ==
          AssetRef{ AssetType::ParticleSystem, m_Smoke });

    m_Scene.GetParticles().Update(0.1f);
    CHECK(Ask("ParticleEmitter.IsPlaying"));
}

TEST_CASE_METHOD(ParticleAPIFixture, "Setting a system of another asset type is rejected", "[scripting][particles]")
{
    CHECK_THROWS(Call("ParticleEmitter.SetSystem", { AssetRef{ AssetType::Prefab, m_Smoke } }));
}
