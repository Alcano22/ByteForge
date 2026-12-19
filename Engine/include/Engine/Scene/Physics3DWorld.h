#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Scene/PhysicsQuery3D.h"

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <vector>

namespace ByteForge
{
    class Scene;
    class Entity;
    struct Rigidbody3DComponent;
    struct RaycastHit3D;

    class BYTEFORGE_API Physics3DWorld : NonCopyable
    {
    public:
        Physics3DWorld();
        ~Physics3DWorld();

        void SetGravity(const glm::vec3& gravity) const;

        void EnsureBodiesCreated(Scene& scene);
        void EnsureBodyCreated(Entity entity);
        void RebuildBody(Entity entity);
        void RebuildParentBody(Entity entity);
        void ReleaseInactive(Entity entity);

        void Step(f32 ts, Scene& scene);

        void OnRigidbodyDestroyed(entt::registry& registry, entt::entity handle);

        void MoveCharacter(Entity entity, const glm::vec3& displacement, f32 deltaTime);
        void TeleportCharacter(Entity entity, const glm::vec3& position);
        void RebuildCharacter(Entity entity);
        void OnCharacterDestroyed(entt::registry& registry, entt::entity handle);

        void Teleport(const Rigidbody3DComponent& rigidbody,
                      const glm::vec3& position, const glm::quat& rotation) const;

        [[nodiscard]] glm::vec3 GetLinearVelocity(const Rigidbody3DComponent& rigidbody) const;
        void SetLinearVelocity(const Rigidbody3DComponent& rigidbody, const glm::vec3& velocity) const;
        [[nodiscard]] glm::vec3 GetAngularVelocity(const Rigidbody3DComponent& rigidbody) const;
        void SetAngularVelocity(const Rigidbody3DComponent& rigidbody, const glm::vec3& velocity) const;
        void AddForce(const Rigidbody3DComponent& rigidbody, const glm::vec3& force) const;
        void AddForceAtPosition(const Rigidbody3DComponent& rigidbody, const glm::vec3& force,
                                const glm::vec3& position) const;
        void AddImpulse(const Rigidbody3DComponent& rigidbody, const glm::vec3& impulse) const;
        void AddTorque(const Rigidbody3DComponent& rigidbody, const glm::vec3& torque) const;

        [[nodiscard]] RaycastHit3D Raycast(const glm::vec3& origin, const glm::vec3& direction, f32 maxDistance,
                                           const Scene& scene, const QueryFilter3D& filter = {}) const;
        [[nodiscard]] std::vector<RaycastHit3D> RaycastAll(const glm::vec3& origin, const glm::vec3& direction,
                                                           f32 maxDistance, const Scene& scene,
                                                           const QueryFilter3D& filter = {});
        [[nodiscard]] RaycastHit3D ShapeCast(const QueryShape3D& shape, const glm::vec3& origin,
                                             const glm::quat& rotation, const glm::vec3& direction, f32 maxDistance,
                                             const Scene& scene, const QueryFilter3D& filter = {}) const;
        [[nodiscard]] std::vector<Entity> Overlap(const QueryShape3D& shape, const glm::vec3& position,
                                                  const glm::quat& rotation, const Scene& scene,
                                                  const QueryFilter3D& filter = {}) const;

    public:
        static constexpr f32 FixedTimestep = 1.0f / 60.0f;
        static constexpr i32 MaxStepsPerFrame = 8;

    private:
        void CreateBody(Entity entity);
        void DestroyBody(Rigidbody3DComponent& rigidbody) const;

        void CreateCharacter(Entity entity);

        void ApplyScaleChanges(Scene& scene);
        void MoveKinematicBodies(Scene& scene) const;
        void SyncTransforms(Scene& scene) const;
        void SyncSensorBodies(Scene& scene) const;
        void DispatchContactEvents(const Scene& scene);

    private:
        struct Impl;
        Scope<Impl> m_Impl;
        f32 m_Accumulator = 0.0f;
    };
}
