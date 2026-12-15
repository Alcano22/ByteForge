#include "Scripting/API/PhysicsAPI.h"
#include "Scripting/API/ScriptQuaternion.h"

#include "Engine/Scene/Collider3DQueries.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/PhysicsQuery3D.h"
#include "Engine/Scene/RaycastHit2D.h"
#include "Engine/Scene/RaycastHit3D.h"
#include "Engine/Scene/ScenePhysics.h"
#include "Engine/Scripting/API/ScriptAPI.h"

#include <cmath>
#include <vector>

namespace ByteForge
{
    namespace Detail
    {
        inline constexpr auto Rigidbody3DTypeValues = ReflectScriptEnumValues<Rigidbody3DComponent::BodyType>();
    }

    template<>
    struct ScriptEnumOf<Rigidbody3DComponent::BodyType>
    {
        static constexpr ScriptEnum Value{ "Body Type 3D", Detail::Rigidbody3DTypeValues };
    };

    namespace
    {
        using BodyType = Rigidbody3DComponent::BodyType;

        struct QueryHit
        {
            EntityRef Entity;
            EntityRef Body;
            glm::vec3 Point{ 0.0f };
            glm::vec3 Normal{ 0.0f };
            f32 Distance = 0.0f;
        };

        std::vector<QueryHit> s_Hits;

        enum class QueryShapeKind : i32 { Sphere, Box, Capsule };

        Scene& RequireScene(const ScriptCallContext& context)
        {
            if (context.ActiveScene == nullptr)
                throw ScriptError("No scene is running");

            return *context.ActiveScene;
        }

        EntityRef ToRef(const Entity entity)
        {
            return entity.IsValid() ? EntityRef{ entity.GetUUID() } : EntityRef{};
        }

        i32 HitCount() { return static_cast<i32>(s_Hits.size()); }

        void Store(const RaycastHit3D& hit)
        {
            s_Hits.push_back({ ToRef(hit.HitEntity), ToRef(hit.Body), hit.Point, hit.Normal, hit.Distance });
        }

        const QueryHit& GetHit(const i32 index)
        {
            if (index < 0 || index >= HitCount())
                throw ScriptError("Hit index {} is out of range, the last query found {} hit(s)", index, s_Hits.size());

            return s_Hits[static_cast<usize>(index)];
        }

        QueryFilter3D MakeFilter(const i32 layerMask, const EntityRef ignore, const bool hitTriggers)
        {
            return { .LayerMask = static_cast<u32>(layerMask), .Ignore = ignore.Id, .HitTriggers = hitTriggers };
        }

        QueryShape3D MakeShape(const i32 kind, const glm::vec3& size)
        {
            switch (static_cast<QueryShapeKind>(kind))
            {
                case QueryShapeKind::Sphere:  return SphereQuery3D{ size.x };
                case QueryShapeKind::Box:     return BoxQuery3D{ size };
                case QueryShapeKind::Capsule: return CapsuleQuery3D{ .Radius = size.x, .Height = size.y };
            }
            throw ScriptError("{} is not a valid query shape", kind);
        }

        EntityRef PhysicsGetHitEntity(const ScriptCallContext&, const i32 index) { return GetHit(index).Entity; }
        EntityRef PhysicsGetHitBody(const ScriptCallContext&, const i32 index) { return GetHit(index).Body; }
        glm::vec3 PhysicsGetHitPoint(const ScriptCallContext&, const i32 index) { return GetHit(index).Point; }
        glm::vec3 PhysicsGetHitNormal(const ScriptCallContext&, const i32 index) { return GetHit(index).Normal; }
        f32 PhysicsGetHitDistance(const ScriptCallContext&, const i32 index) { return GetHit(index).Distance; }

        i32 PhysicsQueryRaycast2D(const ScriptCallContext& context, const glm::vec2& origin,
                                  const glm::vec2& direction, const f32 maxDistance, const i32 layerMask)
        {
            s_Hits.clear();
            const RaycastHit2D hit = RequireScene(context).GetPhysics().Raycast2D(origin, direction, maxDistance,
                                                                                  static_cast<u32>(layerMask));
            if (hit.Hit && hit.HitEntity.IsValid())
            {
                s_Hits.push_back({ ToRef(hit.HitEntity), ToRef(hit.HitEntity), glm::vec3(hit.Point, 0.0f),
                                   glm::vec3(hit.Normal, 0.0f), hit.Distance });
            }
            return HitCount();
        }

        i32 Physics3DQueryRaycast(const ScriptCallContext& context, const glm::vec3& origin,
                                  const glm::vec3& direction, const f32 maxDistance, const i32 layerMask,
                                  const EntityRef ignore, const bool hitTriggers)
        {
            s_Hits.clear();
            if (const RaycastHit3D hit = RequireScene(context).GetPhysics().Raycast3D(origin, direction, maxDistance,
                                                                            MakeFilter(layerMask, ignore, hitTriggers)))
                Store(hit);
            return HitCount();
        }

        i32 Physics3DQueryRaycastAll(const ScriptCallContext& context, const glm::vec3& origin,
                                     const glm::vec3& direction, const f32 maxDistance, const i32 layerMask,
                                     const EntityRef ignore, const bool hitTriggers)
        {
            s_Hits.clear();
            for (const RaycastHit3D& hit : RequireScene(context).GetPhysics().RaycastAll3D(
                     origin, direction, maxDistance, MakeFilter(layerMask, ignore, hitTriggers)))
                Store(hit);
            return HitCount();
        }

        i32 Physics3DQueryShapeCast(const ScriptCallContext& context, const i32 kind, const glm::vec3& size,
                                    const glm::vec4& rotation, const glm::vec3& origin, const glm::vec3& direction,
                                    const f32 maxDistance, const i32 layerMask, const EntityRef ignore,
                                    const bool hitTriggers)
        {
            s_Hits.clear();
            if (const RaycastHit3D hit = RequireScene(context).GetPhysics().ShapeCast3D(
                    MakeShape(kind, size), origin, FromScriptQuaternion(rotation), direction, maxDistance,
                    MakeFilter(layerMask, ignore, hitTriggers)))
                Store(hit);
            return HitCount();
        }

        i32 Physics3DQueryOverlap(const ScriptCallContext& context, const i32 kind, const glm::vec3& size,
                                  const glm::vec4& rotation, const glm::vec3& position, const i32 layerMask,
                                  const EntityRef ignore, const bool hitTriggers)
        {
            s_Hits.clear();
            for (const Entity entity : RequireScene(context).GetPhysics().Overlap3D(
                     MakeShape(kind, size), position, FromScriptQuaternion(rotation),
                     MakeFilter(layerMask, ignore, hitTriggers)))
                s_Hits.push_back({ ToRef(entity), ToRef(FindRigidbody3DOwner(entity)) });
            return HitCount();
        }

        RaycastHit3D CastRay3D(const ScriptCallContext& context, const glm::vec3& origin, const glm::vec3& direction,
                               const f32 maxDistance, const i32 layerMask)
        {
            return RequireScene(context).GetPhysics().Raycast3D(origin, direction, maxDistance,
                                                                { .LayerMask = static_cast<u32>(layerMask) });
        }

        EntityRef Physics3DRaycast(const ScriptCallContext& context, const glm::vec3& origin,
                                   const glm::vec3& direction, const f32 maxDistance, const i32 layerMask)
        {
            return ToRef(CastRay3D(context, origin, direction, maxDistance, layerMask).HitEntity);
        }

        glm::vec3 Physics3DRaycastPoint(const ScriptCallContext& context, const glm::vec3& origin,
                                        const glm::vec3& direction, const f32 maxDistance, const i32 layerMask)
        {
            if (const RaycastHit3D hit = CastRay3D(context, origin, direction, maxDistance, layerMask))
                return hit.Point;

            const f32 length = glm::length(direction);
            return length > 0.0f ? origin + direction / length * maxDistance : origin;
        }

        glm::vec3 Physics3DRaycastNormal(const ScriptCallContext& context, const glm::vec3& origin,
                                         const glm::vec3& direction, const f32 maxDistance, const i32 layerMask)
        {
            const RaycastHit3D hit = CastRay3D(context, origin, direction, maxDistance, layerMask);
            return hit ? hit.Normal : glm::vec3(0.0f);
        }

        f32 Physics3DRaycastDistance(const ScriptCallContext& context, const glm::vec3& origin,
                                     const glm::vec3& direction, const f32 maxDistance, const i32 layerMask)
        {
            const RaycastHit3D hit = CastRay3D(context, origin, direction, maxDistance, layerMask);
            return hit ? hit.Distance : maxDistance;
        }

        bool Rigidbody3DExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<Rigidbody3DComponent>();
        }

        Rigidbody3DComponent& RequireBody(const ScriptCallContext& context, const EntityRef entity)
        {
            auto& rigidbody = context.Require<Rigidbody3DComponent>(entity);
            const Entity target = context.Resolve(entity);
            RequireScene(context).GetPhysics().EnsureRuntimeBody(target);

            if (!rigidbody.HasRuntimeBody())
            {
                throw ScriptError("The Rigidbody 3D of '{}' has no physics body, give it or a child a 3D collider",
                                  target.GetTag());
            }
            return rigidbody;
        }

        Rigidbody3DComponent& RequireBodyOfType(const ScriptCallContext& context, const EntityRef entity,
                                                const BodyType type, const char* action)
        {
            auto& rigidbody = RequireBody(context, entity);
            if (rigidbody.Type != type)
            {
                throw ScriptError("{} needs a {} Rigidbody 3D, '{}' is {}", action,
                                  type == BodyType::Dynamic ? "dynamic" : "kinematic",
                                  context.Resolve(entity).GetTag(), magic_enum::enum_name(rigidbody.Type));
            }
            return rigidbody;
        }

        void ApplySettings(const ScriptCallContext& context, const EntityRef entity)
        {
            const Entity target = context.Resolve(entity);
            if (target.GetComponent<Rigidbody3DComponent>().HasRuntimeBody())
                RequireScene(context).GetPhysics().RebuildRuntimeBody(target);
        }

        glm::vec3 Rigidbody3DGetLinearVelocity(const ScriptCallContext& context, const EntityRef entity)
        {
            return RequireBody(context, entity).GetLinearVelocity();
        }

        void Rigidbody3DSetLinearVelocity(const ScriptCallContext& context, const EntityRef entity,
                                          const glm::vec3& velocity)
        {
            RequireBodyOfType(context, entity, BodyType::Dynamic, "Setting the velocity").SetLinearVelocity(velocity);
        }

        glm::vec3 Rigidbody3DGetAngularVelocity(const ScriptCallContext& context, const EntityRef entity)
        {
            return RequireBody(context, entity).GetAngularVelocity();
        }

        void Rigidbody3DSetAngularVelocity(const ScriptCallContext& context, const EntityRef entity,
                                           const glm::vec3& velocity)
        {
            RequireBodyOfType(context, entity, BodyType::Dynamic, "Setting the angular velocity")
                .SetAngularVelocity(velocity);
        }

        void Rigidbody3DApplyForce(const ScriptCallContext& context, const EntityRef entity, const glm::vec3& force)
        {
            RequireBodyOfType(context, entity, BodyType::Dynamic, "ApplyForce").ApplyForce(force);
        }

        void Rigidbody3DApplyForceAtPosition(const ScriptCallContext& context, const EntityRef entity,
                                             const glm::vec3& force, const glm::vec3& position)
        {
            RequireBodyOfType(context, entity, BodyType::Dynamic, "ApplyForceAtPosition")
                .ApplyForceAtPosition(force, position);
        }

        void Rigidbody3DApplyImpulse(const ScriptCallContext& context, const EntityRef entity,
                                     const glm::vec3& impulse)
        {
            RequireBodyOfType(context, entity, BodyType::Dynamic, "ApplyImpulse").ApplyImpulse(impulse);
        }

        void Rigidbody3DApplyTorque(const ScriptCallContext& context, const EntityRef entity, const glm::vec3& torque)
        {
            RequireBodyOfType(context, entity, BodyType::Dynamic, "ApplyTorque").ApplyTorque(torque);
        }

        BodyType Rigidbody3DGetBodyType(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Rigidbody3DComponent>(entity).Type;
        }

        void Rigidbody3DSetBodyType(const ScriptCallContext& context, const EntityRef entity, const BodyType type)
        {
            context.Require<Rigidbody3DComponent>(entity).Type = type;
            ApplySettings(context, entity);
        }

        f32 Rigidbody3DGetMass(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Rigidbody3DComponent>(entity).Mass;
        }

        void Rigidbody3DSetMass(const ScriptCallContext& context, const EntityRef entity, const f32 mass)
        {
            if (!std::isfinite(mass))
                throw ScriptError("The mass must be a finite number");

            context.Require<Rigidbody3DComponent>(entity).Mass = std::max(mass, Rigidbody3DComponent::MinMass);
            ApplySettings(context, entity);
        }

        f32 Rigidbody3DGetGravityScale(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Rigidbody3DComponent>(entity).GravityScale;
        }

        void Rigidbody3DSetGravityScale(const ScriptCallContext& context, const EntityRef entity, const f32 scale)
        {
            if (!std::isfinite(scale))
                throw ScriptError("The gravity scale must be a finite number");

            context.Require<Rigidbody3DComponent>(entity).GravityScale = scale;
            ApplySettings(context, entity);
        }

        i32 Rigidbody3DGetLayer(const ScriptCallContext& context, const EntityRef entity)
        {
            return static_cast<i32>(context.Require<Rigidbody3DComponent>(entity).Layer);
        }

        void Rigidbody3DSetLayer(const ScriptCallContext& context, const EntityRef entity, const i32 layer)
        {
            if (layer < 0 || layer >= static_cast<i32>(PhysicsLayers::Count))
                throw ScriptError("Physics layers range from 0 to {}, got {}", PhysicsLayers::Count - 1, layer);

            context.Require<Rigidbody3DComponent>(entity).Layer = static_cast<u32>(layer);
            ApplySettings(context, entity);
        }

        void Rigidbody3DMovePosition(const ScriptCallContext& context, const EntityRef entity,
                                     const glm::vec3& position)
        {
            RequireBodyOfType(context, entity, BodyType::Kinematic, "MovePosition");
            const Entity target = context.Resolve(entity);

            TransformComponent world = target.GetWorldTransform();
            world.Position = position;
            target.SetWorldTransform(world);
        }

        void Rigidbody3DMoveRotation(const ScriptCallContext& context, const EntityRef entity,
                                     const glm::vec4& rotation)
        {
            RequireBodyOfType(context, entity, BodyType::Kinematic, "MoveRotation");
            const Entity target = context.Resolve(entity);

            TransformComponent world = target.GetWorldTransform();
            world.Rotation = FromScriptQuaternion(rotation);
            target.SetWorldTransform(world);
        }

        bool CharacterController3DExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<CharacterController3DComponent>();
        }

        const CharacterController3DComponent& GetController(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<CharacterController3DComponent>(entity);
        }

        void CharacterController3DMove(const ScriptCallContext& context, const EntityRef entity,
                                       const glm::vec3& displacement)
        {
            const auto& controller = context.Require<CharacterController3DComponent>(entity);
            const Entity target = context.Resolve(entity);
            RequireScene(context).GetPhysics().MoveCharacter3D(target, displacement);

            if (!controller.HasRuntimeCharacter())
            {
                throw ScriptError("The Character Controller 3D of '{}' could not be created, see the log",
                                  target.GetTag());
            }
        }

        bool CharacterController3DIsGrounded(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetController(context, entity).IsGrounded();
        }

        glm::vec3 CharacterController3DGetGroundNormal(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetController(context, entity).GetGroundNormal();
        }

        glm::vec3 CharacterController3DGetVelocity(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetController(context, entity).GetVelocity();
        }

        i32 CharacterController3DGetCollisionFlags(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetController(context, entity).GetCollisionFlags();
        }

        bool CharacterController3DHitSides(const ScriptCallContext& context, const EntityRef entity)
        {
            return (GetController(context, entity).GetCollisionFlags() & CollisionFlags3D::Sides) != 0;
        }

        bool CharacterController3DHitAbove(const ScriptCallContext& context, const EntityRef entity)
        {
            return (GetController(context, entity).GetCollisionFlags() & CollisionFlags3D::Above) != 0;
        }

        EntityRef CharacterController3DGetHitBody(const ScriptCallContext& context, const EntityRef entity)
        {
            const UUID body = GetController(context, entity).GetCurrentHit().Body;
            return body.IsSet() ? EntityRef{ body } : EntityRef{};
        }

        glm::vec3 CharacterController3DGetHitPoint(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetController(context, entity).GetCurrentHit().Point;
        }

        glm::vec3 CharacterController3DGetHitNormal(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetController(context, entity).GetCurrentHit().Normal;
        }

        glm::vec3 CharacterController3DGetHitMoveDirection(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetController(context, entity).GetCurrentHit().MoveDirection;
        }
    }

    void RegisterPhysicsAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&Rigidbody3DExists>("Rigidbody3D.Exists", "Has Rigidbody 3D", Pure, { "Entity" });
        api.Register<&Rigidbody3DGetLinearVelocity>("Rigidbody3D.GetLinearVelocity", "Get Linear Velocity 3D", Pure, { "Entity" });
        api.Register<&Rigidbody3DSetLinearVelocity>("Rigidbody3D.SetLinearVelocity", "Set Linear Velocity 3D", Impure, { "Entity", "Velocity" });
        api.Register<&Rigidbody3DGetAngularVelocity>("Rigidbody3D.GetAngularVelocity", "Get Angular Velocity 3D", Pure, { "Entity" });
        api.Register<&Rigidbody3DSetAngularVelocity>("Rigidbody3D.SetAngularVelocity", "Set Angular Velocity 3D", Impure, { "Entity", "Velocity" });
        api.Register<&Rigidbody3DApplyForce>("Rigidbody3D.ApplyForce", "Apply Force 3D", Impure, { "Entity", "Force" });
        api.Register<&Rigidbody3DApplyForceAtPosition>("Rigidbody3D.ApplyForceAtPosition", "Apply Force At Position 3D", Impure, { "Entity", "Force", "Position" });
        api.Register<&Rigidbody3DApplyImpulse>("Rigidbody3D.ApplyImpulse", "Apply Impulse 3D", Impure, { "Entity", "Impulse" });
        api.Register<&Rigidbody3DApplyTorque>("Rigidbody3D.ApplyTorque", "Apply Torque 3D", Impure, { "Entity", "Torque" });
        api.Register<&Rigidbody3DGetBodyType>("Rigidbody3D.GetBodyType", "Get Body Type 3D", Pure, { "Entity" });
        api.Register<&Rigidbody3DSetBodyType>("Rigidbody3D.SetBodyType", "Set Body Type 3D", Impure, { "Entity", "Type" });
        api.Register<&Rigidbody3DGetMass>("Rigidbody3D.GetMass", "Get Mass 3D", Pure, { "Entity" });
        api.Register<&Rigidbody3DSetMass>("Rigidbody3D.SetMass", "Set Mass 3D", Impure, { "Entity", "Mass" });
        api.Register<&Rigidbody3DGetGravityScale>("Rigidbody3D.GetGravityScale", "Get Gravity Scale 3D", Pure, { "Entity" });
        api.Register<&Rigidbody3DSetGravityScale>("Rigidbody3D.SetGravityScale", "Set Gravity Scale 3D", Impure, { "Entity", "Scale" });
        api.Register<&Rigidbody3DGetLayer>("Rigidbody3D.GetLayer", "Get Physics Layer 3D", Pure, { "Entity" });
        api.Register<&Rigidbody3DSetLayer>("Rigidbody3D.SetLayer", "Set Physics Layer 3D", Impure, { "Entity", "Layer" });
        api.Register<&Rigidbody3DMovePosition>("Rigidbody3D.MovePosition", "Move Position", Impure, { "Entity", "Position" });
        api.Register<&Rigidbody3DMoveRotation>("Rigidbody3D.MoveRotation", "Move Rotation", Impure, { "Entity", "Rotation" });

        api.Register<&CharacterController3DExists>("CharacterController3D.Exists", "Has Character Controller 3D", Pure, { "Entity" });
        api.Register<&CharacterController3DMove>("CharacterController3D.Move", "Move Character", Impure, { "Entity", "Displacement" });
        api.Register<&CharacterController3DIsGrounded>("CharacterController3D.IsGrounded", "Is Grounded", Pure, { "Entity" });
        api.Register<&CharacterController3DGetGroundNormal>("CharacterController3D.GetGroundNormal", "Get Ground Normal", Pure, { "Entity" });
        api.Register<&CharacterController3DGetVelocity>("CharacterController3D.GetVelocity", "Get Character Velocity", Pure, { "Entity" });
        api.Register<&CharacterController3DHitSides>("CharacterController3D.HitSides", "Hit Sides", Pure, { "Entity" });
        api.Register<&CharacterController3DHitAbove>("CharacterController3D.HitAbove", "Hit Above", Pure, { "Entity" });
        api.Register<&CharacterController3DGetHitBody>("CharacterController3D.GetHitBody", "Get Hit Body", Pure, { "Entity" });
        api.Register<&CharacterController3DGetHitPoint>("CharacterController3D.GetHitPoint", "Get Hit Point", Pure, { "Entity" });
        api.Register<&CharacterController3DGetHitNormal>("CharacterController3D.GetHitNormal", "Get Hit Normal", Pure, { "Entity" });
        api.Register<&CharacterController3DGetHitMoveDirection>("CharacterController3D.GetHitMoveDirection", "Get Hit Move Direction", Pure, { "Entity" });
        api.RegisterHidden<&CharacterController3DGetCollisionFlags>("CharacterController3D.GetCollisionFlags", Pure, { "Entity" });

        api.Register<&Physics3DRaycast>("Physics3D.Raycast", "Raycast 3D", Pure, { "Origin", "Direction", "Max Distance", "Layer Mask" });
        api.Register<&Physics3DRaycastPoint>("Physics3D.RaycastPoint", "Raycast 3D Point", Pure, { "Origin", "Direction", "Max Distance", "Layer Mask" });
        api.Register<&Physics3DRaycastNormal>("Physics3D.RaycastNormal", "Raycast 3D Normal", Pure, { "Origin", "Direction", "Max Distance", "Layer Mask" });
        api.Register<&Physics3DRaycastDistance>("Physics3D.RaycastDistance", "Raycast 3D Distance", Pure, { "Origin", "Direction", "Max Distance", "Layer Mask" });

        api.RegisterHidden<&PhysicsQueryRaycast2D>("Physics.QueryRaycast2D", Impure, { "Origin", "Direction", "Max Distance", "Layer Mask" });
        api.RegisterHidden<&Physics3DQueryRaycast>("Physics3D.QueryRaycast", Impure, { "Origin", "Direction", "Max Distance", "Layer Mask", "Ignore", "Hit Triggers" });
        api.RegisterHidden<&Physics3DQueryRaycastAll>("Physics3D.QueryRaycastAll", Impure, { "Origin", "Direction", "Max Distance", "Layer Mask", "Ignore", "Hit Triggers" });
        api.RegisterHidden<&Physics3DQueryShapeCast>("Physics3D.QueryShapeCast", Impure, { "Shape", "Size", "Rotation", "Origin", "Direction", "Max Distance", "Layer Mask", "Ignore", "Hit Triggers" });
        api.RegisterHidden<&Physics3DQueryOverlap>("Physics3D.QueryOverlap", Impure, { "Shape", "Size", "Rotation", "Position", "Layer Mask", "Ignore", "Hit Triggers" });

        api.RegisterHidden<&PhysicsGetHitEntity>("Physics.GetHitEntity", Pure, { "Index" });
        api.RegisterHidden<&PhysicsGetHitBody>("Physics.GetHitBody", Pure, { "Index" });
        api.RegisterHidden<&PhysicsGetHitPoint>("Physics.GetHitPoint", Pure, { "Index" });
        api.RegisterHidden<&PhysicsGetHitNormal>("Physics.GetHitNormal", Pure, { "Index" });
        api.RegisterHidden<&PhysicsGetHitDistance>("Physics.GetHitDistance", Pure, { "Index" });
    }
}
