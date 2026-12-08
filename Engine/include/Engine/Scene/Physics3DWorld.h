#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace ByteForge
{
    class Scene;
    class Entity;
    struct Rigidbody3DComponent;

    class BYTEFORGE_API Physics3DWorld : NonCopyable
    {
    public:
        Physics3DWorld();
        ~Physics3DWorld();

        void SetGravity(const glm::vec3& gravity) const;

        void EnsureBodiesCreated(Scene& scene);
        void EnsureBodyCreated(Entity entity);
        void RebuildBody(Entity entity);
        void Step(f32 ts, Scene& scene);

        void OnRigidbodyDestroyed(entt::registry& registry, entt::entity handle);

        void Teleport(u32 bodyId, const glm::vec3& position, const glm::quat& rotation) const;

    public:
        static constexpr f32 FixedTimestep = 1.0f / 60.0f;
        static constexpr i32 MaxStepsPerFrame = 8;

    private:
        void CreateBody(Entity entity);
        void DestroyBody(Rigidbody3DComponent& rigidbody) const;

        void ApplyScaleChanges(Scene& scene);
        void MoveKinematicBodies(Scene& scene) const;
        void SyncTransforms(Scene& scene) const;

    private:
        struct Impl;
        Scope<Impl> m_Impl;
        f32 m_Accumulator = 0.0f;
    };
}
