#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Scene/PhysicsLayers.h"
#include "Engine/Scene/PhysicsQuery3D.h"
#include "Engine/Scene/RaycastHit2D.h"
#include "Engine/Scene/RaycastHit3D.h"

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <vector>

namespace ByteForge
{
    class Scene;
    class Entity;
    class Physics2DWorld;
    class Physics3DWorld;

    class BYTEFORGE_API ScenePhysics : NonCopyable
    {
    public:
        ScenePhysics(Scene& scene, entt::registry& registry);
        ~ScenePhysics();

        void Reset();

        void EnsureBodiesCreated();
        void Step(f32 ts);

        void EnsureRuntimeBody(Entity entity);
        void SyncRuntimeBodies(Entity root);
        void RebuildRuntimeBody(Entity entity);

        void OnActiveChanged(Entity root);

        void MoveCharacter3D(Entity entity, const glm::vec3& displacement);

        [[nodiscard]] RaycastHit2D Raycast2D(const glm::vec2& origin, const glm::vec2& direction,
                                             f32 maxDistance, u32 layerMask = PhysicsLayers::AllLayers) const;

        [[nodiscard]] RaycastHit3D Raycast3D(const glm::vec3& origin, const glm::vec3& direction, f32 maxDistance,
                                             const QueryFilter3D& filter = {}) const;
        [[nodiscard]] std::vector<RaycastHit3D> RaycastAll3D(const glm::vec3& origin, const glm::vec3& direction,
                                                             f32 maxDistance, const QueryFilter3D& filter = {}) const;
        [[nodiscard]] RaycastHit3D ShapeCast3D(const QueryShape3D& shape, const glm::vec3& origin,
                                               const glm::quat& rotation, const glm::vec3& direction, f32 maxDistance,
                                               const QueryFilter3D& filter = {}) const;
        [[nodiscard]] std::vector<Entity> Overlap3D(const QueryShape3D& shape, const glm::vec3& position,
                                                    const glm::quat& rotation, const QueryFilter3D& filter = {}) const;

    private:
        void SyncActiveState(Entity entity);

        Physics3DWorld* Use3D();

        void Release2D();
        void Release3D();

    private:
        Scene& m_Scene;
        entt::registry& m_Registry;

        Scope<Physics2DWorld> m_World2D;
        Scope<Physics3DWorld> m_World3D;
    };
}
