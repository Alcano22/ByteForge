#include "Engine/Scene/Physics2DWorld.h"
#include "Engine/Scene/ColliderGeometry.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneRuntime.h"
#include "Engine/Scene/RaycastHit2D.h"
#include "Engine/Scene/TilemapCollision.h"

#include <entt/entt.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "Engine/Scene/SceneRuntime.h"

namespace ByteForge
{
    namespace
    {
        b2BodyType ToBox2DBodyType(const Rigidbody2DComponent::BodyType type)
        {
            switch (type)
            {
                case Rigidbody2DComponent::BodyType::Static:    return b2_staticBody;
                case Rigidbody2DComponent::BodyType::Kinematic: return b2_kinematicBody;
                case Rigidbody2DComponent::BodyType::Dynamic:   return b2_dynamicBody;
            }

            return b2_staticBody;
        }

        void* PackEntity(const entt::entity handle)
        {
            return reinterpret_cast<void*>(static_cast<uintptr_t>(entt::to_integral(handle)));
        }

        entt::entity UnpackEntity(void* userData)
        {
            return static_cast<entt::entity>(reinterpret_cast<uintptr_t>(userData));
        }

        Entity ResolveEntity(const b2ShapeId shapeId, const Scene& scene)
        {
            if (!b2Shape_IsValid(shapeId))
                return {};

            return Entity(UnpackEntity(b2Body_GetUserData(b2Shape_GetBody(shapeId))), const_cast<Scene*>(&scene));
        }

        PhysicsMaterial2D ResolveMaterial(const Ref<PhysicsMaterial2DAsset>& colliderMaterial,
                                          const Rigidbody2DComponent& rigidbody)
        {
            if (colliderMaterial)
                return colliderMaterial->GetData();
            if (rigidbody.Material)
                return rigidbody.Material->GetData();
            return {};
        }

        b2ShapeDef MakeShapeDef(const f32 density, const bool isSensor, const PhysicsMaterial2D& material,
                                const Rigidbody2DComponent& rigidbody)
        {
            b2ShapeDef shapeDef = b2DefaultShapeDef();
            shapeDef.density = density;
            shapeDef.material.friction = material.Friction;
            shapeDef.material.restitution = material.Bounciness;
            shapeDef.isSensor = isSensor;
            shapeDef.enableSensorEvents = true;
            shapeDef.enableContactEvents = true;
            shapeDef.filter.categoryBits = PhysicsLayers::ToBit(rigidbody.Layer);
            shapeDef.filter.maskBits = rigidbody.CollisionMask;
            return shapeDef;
        }

        b2Polygon MakeBox(const BoxColliderGeometry& geometry)
        {
            return b2MakeOffsetBox(geometry.HalfExtents.x, geometry.HalfExtents.y,
                                   { geometry.Center.x, geometry.Center.y }, b2MakeRot(0.0f));
        }

        b2Circle MakeCircle(const CircleColliderGeometry& geometry)
        {
            return { .center = { geometry.Center.x, geometry.Center.y }, .radius = geometry.Radius };
        }

        void ResizeShapes(const Entity entity, const b2BodyId body, const glm::vec2 scale)
        {
            std::array<b2ShapeId, 4> shapes{};
            const i32 count = b2Body_GetShapes(body, shapes.data(), static_cast<i32>(shapes.size()));

            for (const b2ShapeId shape : std::span(shapes).first(static_cast<usize>(std::max(count, 0))))
            {
                switch (b2Shape_GetType(shape))
                {
                    case b2_polygonShape:
                        if (const auto* box = entity.TryGetComponent<BoxCollider2DComponent>())
                        {
                            const b2Polygon polygon = MakeBox(GetColliderGeometry(*box, scale));
                            b2Shape_SetPolygon(shape, &polygon);
                        }
                        break;

                    case b2_circleShape:
                        if (const auto* circle = entity.TryGetComponent<CircleCollider2DComponent>())
                        {
                            const b2Circle circleShape = MakeCircle(GetColliderGeometry(*circle, scale));
                            b2Shape_SetCircle(shape, &circleShape);
                        }
                        break;

                    default:
                        break;
                }
            }

            b2Body_ApplyMassFromShapes(body);
        }
    }

    Physics2DWorld::Physics2DWorld()
    {
        const b2WorldDef def = b2DefaultWorldDef();
        m_World = b2CreateWorld(&def);
    }

    Physics2DWorld::~Physics2DWorld() { b2DestroyWorld(m_World); }

    void Physics2DWorld::SetGravity(const glm::vec2& gravity) const
    {
        b2World_SetGravity(m_World, { gravity.x, gravity.y });
    }

    void Physics2DWorld::CreateBody(const Entity entity) const
    {
        Rigidbody2DComponent& rigidbody = entity.GetComponent<Rigidbody2DComponent>();
        if (rigidbody.m_RuntimeBodyId != 0) return;

        const TransformComponent transform = entity.GetWorldTransform();
        const glm::vec2 scale = transform.GetScale2D();

        b2BodyDef bodyDef = b2DefaultBodyDef();
        bodyDef.type = ToBox2DBodyType(rigidbody.Type);
        bodyDef.position = { transform.Position.x, transform.Position.y };
        bodyDef.rotation = b2MakeRot(transform.GetRotation2D());
        bodyDef.fixedRotation = rigidbody.FixedRotation;
        bodyDef.gravityScale = rigidbody.GravityScale;
        bodyDef.userData = PackEntity(entity.GetHandle());
        bodyDef.isEnabled = entity.IsActiveInHierarchy();

        const b2BodyId body = b2CreateBody(m_World, &bodyDef);
        rigidbody.m_RuntimeBodyId = b2StoreBodyId(body);
        rigidbody.m_RuntimeScale = scale;

        if (entity.HasComponent<BoxCollider2DComponent>())
        {
            const auto& collider = entity.GetComponent<BoxCollider2DComponent>();
            const b2ShapeDef shapeDef = MakeShapeDef(collider.Density, collider.IsSensor,
                                                     ResolveMaterial(collider.Material, rigidbody), rigidbody);

            const b2Polygon box = MakeBox(GetColliderGeometry(collider, scale));
            b2CreatePolygonShape(body, &shapeDef, &box);
        }

        if (entity.HasComponent<CircleCollider2DComponent>())
        {
            const auto& collider = entity.GetComponent<CircleCollider2DComponent>();
            const b2ShapeDef shapeDef = MakeShapeDef(collider.Density, collider.IsSensor,
                                                     ResolveMaterial(collider.Material, rigidbody), rigidbody);

            const b2Circle circle = MakeCircle(GetColliderGeometry(collider, scale));
            b2CreateCircleShape(body, &shapeDef, &circle);
        }

        if (auto* collider = entity.TryGetComponent<TilemapCollider2DComponent>())
        {
            if (const auto* tilemap = entity.TryGetComponent<TilemapComponent>())
            {
                const b2ShapeDef shapeDef = MakeShapeDef(collider->Density, collider->IsSensor,
                                                         ResolveMaterial(collider->Material, rigidbody), rigidbody);

                for (const BoxColliderGeometry& geometry : GetTilemapColliderBoxes(*tilemap, scale))
                {
                    const b2Polygon box = MakeBox(geometry);
                    b2CreatePolygonShape(body, &shapeDef, &box);
                }

                collider->m_BuiltRevision = tilemap->GetRevision();
            }
        }
    }

    void Physics2DWorld::OnRigidbodyDestroyed(entt::registry& registry, const entt::entity handle) const
    {
        auto& rigidbody = registry.get<Rigidbody2DComponent>(handle);
        if (rigidbody.m_RuntimeBodyId == 0) return;

        b2DestroyBody(b2LoadBodyId(rigidbody.m_RuntimeBodyId));
        rigidbody.m_RuntimeBodyId = 0;
    }

    RaycastHit2D Physics2DWorld::Raycast2D(const glm::vec2& origin, const glm::vec2& direction,
                                           const f32 maxDistance, const Scene& scene, const u32 layerMask) const
    {
        RaycastHit2D result;

        const f32 length = glm::length(direction);
        if (length <= 0.0f || maxDistance <= 0.0f)
            return result;

        const glm::vec2 normalizedDirection = direction / length;
        const b2Vec2 translation{ normalizedDirection.x * maxDistance, normalizedDirection.y * maxDistance };

        const b2QueryFilter filter{ .categoryBits = ~u64{ 0 }, .maskBits = layerMask };
        const b2RayResult hit = b2World_CastRayClosest(m_World, { origin.x, origin.y }, translation, filter);

        result.Hit = hit.hit;
        if (!result.Hit)
            return result;

        result.HitEntity = ResolveEntity(hit.shapeId, scene);
        result.Point = { hit.point.x, hit.point.y };
        result.Normal = { hit.normal.x, hit.normal.y };
        result.Distance = hit.fraction * maxDistance;

        return result;
    }

    void Physics2DWorld::EnsureBodiesCreated(Scene& scene) const
    {
        scene.Each<Rigidbody2DComponent>([this](const Entity entity, Rigidbody2DComponent&)
        {
            CreateBody(entity);
        });
    }

    void Physics2DWorld::EnsureBodyCreated(const Entity entity) const
    {
        if (entity.IsValid() && entity.HasComponent<Rigidbody2DComponent>())
            CreateBody(entity);
    }

    void Physics2DWorld::RebuildBody(const Entity entity) const
    {
        auto* rigidbody = entity.TryGetComponent<Rigidbody2DComponent>();
        if (rigidbody == nullptr || rigidbody->m_RuntimeBodyId == 0) return;

        const b2BodyId old = b2LoadBodyId(rigidbody->m_RuntimeBodyId);
        const b2Vec2 linearVelocity = b2Body_GetLinearVelocity(old);
        const f32 angularVelocity = b2Body_GetAngularVelocity(old);

        b2DestroyBody(old);
        rigidbody->m_RuntimeBodyId = 0;

        CreateBody(entity);

        const b2BodyId body = b2LoadBodyId(rigidbody->m_RuntimeBodyId);
        b2Body_SetLinearVelocity(body, linearVelocity);
        b2Body_SetAngularVelocity(body, angularVelocity);
    }

    void Physics2DWorld::SyncActiveState(const Entity entity) const
    {
        const auto* rigidbody = entity.TryGetComponent<Rigidbody2DComponent>();
        if (rigidbody == nullptr || rigidbody->m_RuntimeBodyId == 0) return;

        const b2BodyId body = b2LoadBodyId(rigidbody->m_RuntimeBodyId);
        const bool active = entity.IsActiveInHierarchy();
        if (b2Body_IsEnabled(body) == active) return;

        if (!active)
        {
            b2Body_Disable(body);
            return;
        }

        const TransformComponent world = entity.GetWorldTransform();
        rigidbody->Teleport(glm::vec2(world.Position), world.GetRotation2D());
        b2Body_Enable(body);
    }

    void Physics2DWorld::ApplyScaleChanges(Scene& scene) const
    {
        scene.Each<Rigidbody2DComponent>([this](const Entity entity, Rigidbody2DComponent& rigidbody)
        {
            if (rigidbody.m_RuntimeBodyId == 0) return;

            const glm::vec2 scale = entity.GetWorldTransform().GetScale2D();
            if (scale == rigidbody.m_RuntimeScale) return;

            rigidbody.m_RuntimeScale = scale;

            if (entity.HasComponent<TilemapCollider2DComponent>())
            {
                RebuildBody(entity);
                return;
            }

            ResizeShapes(entity, b2LoadBodyId(rigidbody.m_RuntimeBodyId), scale);
        });
    }

    void Physics2DWorld::ApplyTilemapChanges(Scene& scene) const
    {
        scene.Each<TilemapCollider2DComponent>([this](const Entity entity, const TilemapCollider2DComponent& collider)
        {
            const auto* tilemap = entity.TryGetComponent<TilemapComponent>();
            const auto* rigidbody = entity.TryGetComponent<Rigidbody2DComponent>();
            if (tilemap == nullptr || rigidbody == nullptr || rigidbody->m_RuntimeBodyId == 0) return;

            if (collider.m_BuiltRevision != tilemap->GetRevision())
                RebuildBody(entity);
        });
    }

    void Physics2DWorld::Step(const f32 ts, Scene& scene)
    {
        ApplyScaleChanges(scene);
        ApplyTilemapChanges(scene);

        m_Accumulator += ts;

        i32 steps = 0;
        while (m_Accumulator >= FixedTimestep && steps < MaxStepsPerFrame)
        {
            b2World_Step(m_World, FixedTimestep, 4);

            SyncTransforms(scene);
            DispatchSensorEvents(scene);
            DispatchContactEvents(scene);

            m_Accumulator -= FixedTimestep;
            ++steps;
        }

        if (m_Accumulator >= FixedTimestep)
            m_Accumulator = 0.0f;
    }

    void Physics2DWorld::SyncTransforms(Scene& scene) const
    {
        std::vector<std::pair<u32, Entity>> moved;

        scene.Each<Rigidbody2DComponent>([&moved](const Entity entity, const Rigidbody2DComponent& rigidbody)
        {
            if (rigidbody.m_RuntimeBodyId == 0) return;

            const b2BodyId body = b2LoadBodyId(rigidbody.m_RuntimeBodyId);
            if (b2Body_GetType(body) == b2_staticBody || !b2Body_IsAwake(body)) return;

            u32 depth = 0;
            for (Entity parent = entity.GetParent(); parent.IsValid(); parent = parent.GetParent())
                ++depth;

            moved.emplace_back(depth, entity);
        });

        std::ranges::sort(moved, {}, &std::pair<u32, Entity>::first);

        for (const auto& item : moved)
        {
            const Entity entity = item.second;
            const b2BodyId body = b2LoadBodyId(entity.GetComponent<Rigidbody2DComponent>().m_RuntimeBodyId);
            const b2Vec2 position = b2Body_GetPosition(body);

            TransformComponent world = entity.GetWorldTransform();
            world.Position.x = position.x;
            world.Position.y = position.y;
            world.SetRotation2D(b2Rot_GetAngle(b2Body_GetRotation(body)));
            scene.SetWorldTransform(entity, world);
        }
    }

    void Physics2DWorld::DispatchSensorEvents(const Scene& scene) const
    {
        const b2SensorEvents events = b2World_GetSensorEvents(m_World);

        for (i32 i = 0; i < events.beginCount; ++i)
        {
            const b2SensorBeginTouchEvent& event = events.beginEvents[i];
            const Entity sensorEntity = ResolveEntity(event.sensorShapeId, scene);
            const Entity visitorEntity = ResolveEntity(event.visitorShapeId, scene);

            if (!sensorEntity.IsValid() || !visitorEntity.IsValid()) continue;

            SceneRuntime::DispatchSensorEvent(sensorEntity, visitorEntity, true);
            SceneRuntime::DispatchSensorEvent(visitorEntity, sensorEntity, true);
        }

        for (i32 i = 0; i < events.endCount; ++i)
        {
            const b2SensorEndTouchEvent& event = events.endEvents[i];
            const Entity sensorEntity = ResolveEntity(event.sensorShapeId, scene);
            const Entity visitorEntity = ResolveEntity(event.visitorShapeId, scene);

            if (!sensorEntity.IsValid() || !visitorEntity.IsValid()) continue;

            SceneRuntime::DispatchSensorEvent(sensorEntity, visitorEntity, false);
            SceneRuntime::DispatchSensorEvent(visitorEntity, sensorEntity, false);
        }
    }

    void Physics2DWorld::DispatchContactEvents(const Scene& scene) const
    {
        const b2ContactEvents events = b2World_GetContactEvents(m_World);

        for (i32 i = 0; i < events.beginCount; ++i)
        {
            const b2ContactBeginTouchEvent& event = events.beginEvents[i];
            const Entity entityA = ResolveEntity(event.shapeIdA, scene);
            const Entity entityB = ResolveEntity(event.shapeIdB, scene);

            if (!entityA.IsValid() || !entityB.IsValid()) continue;

            SceneRuntime::DispatchCollisionEvent(entityA, entityB, true);
            SceneRuntime::DispatchCollisionEvent(entityB, entityA, true);
        }

        for (i32 i = 0; i < events.endCount; ++i)
        {
            const b2ContactEndTouchEvent& event = events.endEvents[i];
            const Entity entityA = ResolveEntity(event.shapeIdA, scene);
            const Entity entityB = ResolveEntity(event.shapeIdB, scene);

            if (!entityA.IsValid() || !entityB.IsValid()) continue;

            SceneRuntime::DispatchCollisionEvent(entityA, entityB, false);
            SceneRuntime::DispatchCollisionEvent(entityB, entityA, false);
        }
    }
}
