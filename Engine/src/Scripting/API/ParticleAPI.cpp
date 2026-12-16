#include "Scripting/API/ParticleAPI.h"

#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Scene/Components/ParticleEmitterComponent.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneParticles.h"
#include "Engine/Scripting/API/ScriptAPI.h"

namespace ByteForge
{
    namespace
    {
        struct EmitterTarget
        {
            Entity Target;
            ParticleEmitterComponent& Component;
            SceneParticles& Particles;
        };

        EmitterTarget RequireEmitter(const ScriptCallContext& context, const EntityRef entity)
        {
            auto& component = context.Require<ParticleEmitterComponent>(entity);
            return { context.Resolve(entity), component, context.ActiveScene->GetParticles() };
        }

        bool ParticleEmitterExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<ParticleEmitterComponent>();
        }

        void ParticleEmitterPlay(const ScriptCallContext& context, const EntityRef entity)
        {
            const EmitterTarget emitter = RequireEmitter(context, entity);
            if (!emitter.Component.System.IsSet())
                throw ScriptError("ParticleEmitter.Play needs a particle system on the emitter");

            emitter.Particles.Play(emitter.Target);
        }

        void ParticleEmitterStop(const ScriptCallContext& context, const EntityRef entity)
        {
            const EmitterTarget emitter = RequireEmitter(context, entity);
            emitter.Particles.Stop(emitter.Target);
        }

        void ParticleEmitterStopEmitting(const ScriptCallContext& context, const EntityRef entity)
        {
            const EmitterTarget emitter = RequireEmitter(context, entity);
            emitter.Particles.StopEmitting(emitter.Target);
        }

        bool ParticleEmitterIsPlaying(const ScriptCallContext& context, const EntityRef entity)
        {
            const EmitterTarget emitter = RequireEmitter(context, entity);
            return emitter.Particles.IsPlaying(emitter.Target);
        }

        bool ParticleEmitterIsEmitting(const ScriptCallContext& context, const EntityRef entity)
        {
            const EmitterTarget emitter = RequireEmitter(context, entity);
            return emitter.Particles.IsEmitting(emitter.Target);
        }

        ParticleSystemHandle ParticleEmitterGetSystem(const ScriptCallContext& context, const EntityRef entity)
        {
            return ParticleSystemHandle{ context.Require<ParticleEmitterComponent>(entity).System };
        }

        void ParticleEmitterSetSystem(const ScriptCallContext& context, const EntityRef entity,
                                      const ParticleSystemHandle system)
        {
            AssetMetadata metadata;
            if (system.IsSet() && (!AssetRegistry::TryGetMetadata(system.Handle, metadata) ||
                                   metadata.Type != AssetType::ParticleSystem))
                throw ScriptError("ParticleEmitter.SetSystem needs an existing particle system");

            const EmitterTarget emitter = RequireEmitter(context, entity);
            if (emitter.Component.System == system.Handle) return;

            const bool playing = emitter.Particles.IsPlaying(emitter.Target);
            emitter.Component.System = system.Handle;

            if (!playing) return;

            if (system.IsSet())
                emitter.Particles.Play(emitter.Target);
            else
                emitter.Particles.Stop(emitter.Target);
        }
    }

    void RegisterParticleAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&ParticleEmitterExists>("ParticleEmitter.Exists", "Has Particle Emitter", Pure, { "Entity" });
        api.Register<&ParticleEmitterPlay>("ParticleEmitter.Play", "Play Particles", Impure, { "Entity" });
        api.Register<&ParticleEmitterStop>("ParticleEmitter.Stop", "Stop Particles", Impure, { "Entity" });
        api.Register<&ParticleEmitterStopEmitting>("ParticleEmitter.StopEmitting", "Stop Emitting Particles", Impure, { "Entity" });
        api.Register<&ParticleEmitterIsPlaying>("ParticleEmitter.IsPlaying", "Are Particles Playing", Pure, { "Entity" });
        api.Register<&ParticleEmitterIsEmitting>("ParticleEmitter.IsEmitting", "Are Particles Emitting", Pure, { "Entity" });
        api.Register<&ParticleEmitterGetSystem>("ParticleEmitter.GetSystem", "Get Particle System", Pure, { "Entity" });
        api.Register<&ParticleEmitterSetSystem>("ParticleEmitter.SetSystem", "Set Particle System", Impure, { "Entity", "System" });
    }
}
