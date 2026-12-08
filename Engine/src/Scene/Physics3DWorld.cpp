#include "Engine/Scene/Physics3DWorld.h"
#include "Engine/Core/Log.h"
#include "Engine/Scene/ColliderGeometry3D.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Scene.h"
#include "Physics/JoltRuntime.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/GroupFilter.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <numbers>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr JPH::uint MaxBodies = 65536;
        constexpr JPH::uint MaxBodyPairs = 65536;
        constexpr JPH::uint MaxContactConstraints = 10240;

        constexpr JPH::ObjectLayer NonMovingLayer = 0;
        constexpr JPH::ObjectLayer MovingLayer = 1;
        constexpr JPH::BroadPhaseLayer NonMovingBroadPhase{ 0 };
        constexpr JPH::BroadPhaseLayer MovingBroadPhase{ 1 };

        class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface
        {
        public:
            [[nodiscard]] JPH::uint GetNumBroadPhaseLayers() const override { return 2; }

            [[nodiscard]] JPH::BroadPhaseLayer GetBroadPhaseLayer(const JPH::ObjectLayer layer) const override
            {
                return layer == NonMovingLayer ? NonMovingBroadPhase : MovingBroadPhase;
            }

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
            [[nodiscard]] const char* GetBroadPhaseLayerName(const JPH::BroadPhaseLayer layer) const override
            {
                return layer == NonMovingBroadPhase ? "NonMoving" : "Moving";
            }
#endif
        };

        class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter
        {
        public:
            [[nodiscard]] bool ShouldCollide(const JPH::ObjectLayer layer,
                                             const JPH::BroadPhaseLayer broadPhase) const override
            {
                return layer == MovingLayer || broadPhase == MovingBroadPhase;
            }
        };

        class ObjectPairs final : public JPH::ObjectLayerPairFilter
        {
        public:
            [[nodiscard]] bool ShouldCollide(const JPH::ObjectLayer a, const JPH::ObjectLayer b) const override
            {
                return a == MovingLayer || b == MovingLayer;
            }
        };

        class LayerGroupFilter final : public JPH::GroupFilter
        {
        public:
            [[nodiscard]] bool CanCollide(const JPH::CollisionGroup& a, const JPH::CollisionGroup& b) const override
            {
                return (PhysicsLayers::ToBit(a.GetGroupID()) & b.GetSubGroupID()) != 0 &&
                       (PhysicsLayers::ToBit(b.GetGroupID()) & a.GetSubGroupID()) != 0;
            }
        };

        JPH::Vec3 ToJolt(const glm::vec3& v) { return { v.x, v.y, v.z }; }
        JPH::Quat ToJolt(const glm::quat& q) { return { q.x, q.y, q.z, q.w }; }
        glm::vec3 ToGlm(const JPH::Vec3Arg v) { return { v.GetX(), v.GetY(), v.GetZ() }; }
        glm::quat ToGlm(const JPH::QuatArg q) { return { q.GetW(), q.GetX(), q.GetY(), q.GetZ() }; }

        JPH::EMotionType ToMotionType(const Rigidbody3DComponent::BodyType type)
        {
            switch (type)
            {
                case Rigidbody3DComponent::BodyType::Static:    return JPH::EMotionType::Static;
                case Rigidbody3DComponent::BodyType::Kinematic: return JPH::EMotionType::Kinematic;
                case Rigidbody3DComponent::BodyType::Dynamic:   return JPH::EMotionType::Dynamic;
            }
            return JPH::EMotionType::Static;
        }

        JPH::EAllowedDOFs AllowedDOFs(const Rigidbody3DComponent& rigidbody)
        {
            JPH::EAllowedDOFs dofs = JPH::EAllowedDOFs::None;
            if (!rigidbody.LockPosition.x) dofs = dofs | JPH::EAllowedDOFs::TranslationX;
            if (!rigidbody.LockPosition.y) dofs = dofs | JPH::EAllowedDOFs::TranslationY;
            if (!rigidbody.LockPosition.z) dofs = dofs | JPH::EAllowedDOFs::TranslationZ;
            if (!rigidbody.LockRotation.x) dofs = dofs | JPH::EAllowedDOFs::RotationX;
            if (!rigidbody.LockRotation.y) dofs = dofs | JPH::EAllowedDOFs::RotationY;
            if (!rigidbody.LockRotation.z) dofs = dofs | JPH::EAllowedDOFs::RotationZ;
            return dofs;
        }

        glm::quat CapsuleRotation(const ColliderAxis axis)
        {
            constexpr f32 quarter = std::numbers::pi_v<f32> * 0.5f;
            switch (axis)
            {
                case ColliderAxis::X: return glm::angleAxis(-quarter, glm::vec3(0.0f, 0.0f, 1.0f));
                case ColliderAxis::Y: return { 1.0f, 0.0f, 0.0f, 0.0f };
                case ColliderAxis::Z: return glm::angleAxis(quarter, glm::vec3(1.0f, 0.0f, 0.0f));
            }
            return { 1.0f, 0.0f, 0.0f, 0.0f };
        }

        struct ShapePart
        {
            JPH::Ref<JPH::ShapeSettings> Shape;
            glm::vec3 Position{ 0.0f };
            glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
        };

        std::vector<ShapePart> CollectShapes(const Entity entity, const glm::vec3& scale)
        {
            std::vector<ShapePart> parts;

            if (const auto* box = entity.TryGetComponent<BoxCollider3DComponent>())
            {
                const BoxGeometry3D geometry = GetColliderGeometry(*box, scale);
                const f32 smallest = std::min({ geometry.HalfExtents.x, geometry.HalfExtents.y, geometry.HalfExtents.z });
                const f32 convexRadius = std::min(JPH::cDefaultConvexRadius, smallest * 0.5f);
                parts.push_back({ new JPH::BoxShapeSettings(ToJolt(geometry.HalfExtents), convexRadius), geometry.Center });
            }

            if (const auto* sphere = entity.TryGetComponent<SphereCollider3DComponent>())
            {
                const SphereGeometry3D geometry = GetColliderGeometry(*sphere, scale);
                parts.push_back({ new JPH::SphereShapeSettings(geometry.Radius), geometry.Center });
            }

            if (const auto* capsule = entity.TryGetComponent<CapsuleCollider3DComponent>())
            {
                const CapsuleGeometry3D geometry = GetColliderGeometry(*capsule, scale);
                if (geometry.HalfHeight <= 0.0f)
                    parts.push_back({ new JPH::SphereShapeSettings(geometry.Radius), geometry.Center });
                else
                {
                    parts.push_back({ new JPH::CapsuleShapeSettings(geometry.HalfHeight, geometry.Radius),
                                      geometry.Center, CapsuleRotation(geometry.Axis) });
                }
            }

            return parts;
        }

        JPH::ShapeSettings::ShapeResult BuildShape(const std::vector<ShapePart>& parts)
        {
            if (parts.size() == 1)
            {
                const ShapePart& part = parts.front();
                if (part.Position == glm::vec3(0.0f) && part.Rotation == glm::quat(1.0f, 0.0f, 0.0f, 0.0f))
                    return part.Shape->Create();

                return JPH::RotatedTranslatedShapeSettings(ToJolt(part.Position), ToJolt(part.Rotation), part.Shape)
                    .Create();
            }

            JPH::StaticCompoundShapeSettings compound;
            for (const ShapePart& part : parts)
                compound.AddShape(ToJolt(part.Position), ToJolt(part.Rotation), part.Shape);
            return compound.Create();
        }

        u32 Depth(const Entity entity)
        {
            u32 depth = 0;
            for (Entity parent = entity.GetParent(); parent.IsValid(); parent = parent.GetParent())
                ++depth;
            return depth;
        }
    }

    struct Physics3DWorld::Impl
    {
        JoltRuntime& Runtime = JoltRuntime::Get();

        BroadPhaseLayers BroadPhase;
        ObjectVsBroadPhase ObjectVsBroadPhaseFilter;
        ObjectPairs ObjectPairFilter;
        JPH::Ref<LayerGroupFilter> Layers = new LayerGroupFilter();

        JPH::PhysicsSystem System;
    };

    Physics3DWorld::Physics3DWorld()
        : m_Impl(MakeScope<Impl>())
    {
        m_Impl->System.Init(MaxBodies, 0, MaxBodyPairs, MaxContactConstraints,
                            m_Impl->BroadPhase, m_Impl->ObjectVsBroadPhaseFilter, m_Impl->ObjectPairFilter);
        SetGravity({ 0.0f, -9.81f, 0.0f });
    }

    Physics3DWorld::~Physics3DWorld() = default;

    void Physics3DWorld::SetGravity(const glm::vec3& gravity) const
    {
        m_Impl->System.SetGravity(ToJolt(gravity));
    }

    void Physics3DWorld::CreateBody(const Entity entity)
    {
        auto& rigidbody = entity.GetComponent<Rigidbody3DComponent>();
        if (rigidbody.HasRuntimeBody() || rigidbody.m_RuntimeFailed) return;

        const TransformComponent world = entity.GetWorldTransform();
        rigidbody.m_RuntimeScale = world.Scale;

        const std::string& name = entity.GetComponent<TagComponent>().Tag;

        const std::vector<ShapePart> parts = CollectShapes(entity, world.Scale);
        if (parts.empty())
        {
            rigidbody.m_RuntimeFailed = true;
            CORE_WARN("Physics3D: '{}' has a Rigidbody 3D but no 3D collider, it takes no part in physics", name);
            return;
        }

        const JPH::ShapeSettings::ShapeResult shape = BuildShape(parts);
        if (shape.HasError())
        {
            rigidbody.m_RuntimeFailed = true;
            CORE_WARN("Physics3D: the colliders of '{}' are invalid: {}", name, shape.GetError().c_str());
            return;
        }

        JPH::EMotionType motion = ToMotionType(rigidbody.Type);
        const JPH::EAllowedDOFs dofs = AllowedDOFs(rigidbody);
        if (motion == JPH::EMotionType::Dynamic && dofs == JPH::EAllowedDOFs::None)
            motion = JPH::EMotionType::Static;

        JPH::BodyCreationSettings settings(shape.Get(), ToJolt(world.Position), ToJolt(glm::normalize(world.Rotation)),
                                           motion, motion == JPH::EMotionType::Static ? NonMovingLayer : MovingLayer);
        settings.mUserData = static_cast<JPH::uint64>(entt::to_integral(entity.m_Handle));
        settings.mCollisionGroup = JPH::CollisionGroup(m_Impl->Layers, rigidbody.Layer, rigidbody.CollisionMask);
        settings.mGravityFactor = rigidbody.GravityScale;
        settings.mLinearDamping = std::max(rigidbody.LinearDamping, 0.0f);
        settings.mAngularDamping = std::max(rigidbody.AngularDamping, 0.0f);
        settings.mMotionQuality = rigidbody.ContinuousCollision ? JPH::EMotionQuality::LinearCast
                                                                : JPH::EMotionQuality::Discrete;

        if (motion == JPH::EMotionType::Dynamic)
        {
            settings.mAllowedDOFs = dofs;
            settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
            settings.mMassPropertiesOverride.mMass = std::max(rigidbody.Mass, Rigidbody3DComponent::MinMass);
        }

        JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();
        const JPH::BodyID id = bodies.CreateAndAddBody(settings, motion == JPH::EMotionType::Static
                                                                     ? JPH::EActivation::DontActivate
                                                                     : JPH::EActivation::Activate);
        if (id.IsInvalid())
        {
            rigidbody.m_RuntimeFailed = true;
            CORE_ERROR("Physics3D: no room for '{}', the world holds at most {} bodies", name, MaxBodies);
            return;
        }

        rigidbody.m_RuntimeBodyId = id.GetIndexAndSequenceNumber();
        rigidbody.m_RuntimeWorld = this;
    }

    void Physics3DWorld::DestroyBody(Rigidbody3DComponent& rigidbody) const
    {
        if (!rigidbody.HasRuntimeBody()) return;

        JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();
        const JPH::BodyID id(rigidbody.m_RuntimeBodyId);
        bodies.RemoveBody(id);
        bodies.DestroyBody(id);

        rigidbody.m_RuntimeBodyId = Rigidbody3DComponent::InvalidBodyId;
        rigidbody.m_RuntimeWorld = nullptr;
    }

    void Physics3DWorld::OnRigidbodyDestroyed(entt::registry& registry, const entt::entity handle)
    {
        DestroyBody(registry.get<Rigidbody3DComponent>(handle));
    }

    void Physics3DWorld::EnsureBodiesCreated(Scene& scene)
    {
        scene.Each<Rigidbody3DComponent>([this](const Entity entity, Rigidbody3DComponent&)
        {
            CreateBody(entity);
        });
    }

    void Physics3DWorld::EnsureBodyCreated(const Entity entity)
    {
        if (entity.IsValid() && entity.HasComponent<Rigidbody3DComponent>())
            CreateBody(entity);
    }

    void Physics3DWorld::RebuildBody(const Entity entity)
    {
        auto* rigidbody = entity.TryGetComponent<Rigidbody3DComponent>();
        if (rigidbody == nullptr) return;

        JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();

        glm::vec3 linear{ 0.0f };
        glm::vec3 angular{ 0.0f };
        if (rigidbody->HasRuntimeBody())
        {
            const JPH::BodyID id(rigidbody->m_RuntimeBodyId);
            linear = ToGlm(bodies.GetLinearVelocity(id));
            angular = ToGlm(bodies.GetAngularVelocity(id));
            DestroyBody(*rigidbody);
        }

        rigidbody->m_RuntimeFailed = false;
        CreateBody(entity);

        if (rigidbody->HasRuntimeBody() && rigidbody->Type == Rigidbody3DComponent::BodyType::Dynamic)
        {
            const JPH::BodyID id(rigidbody->m_RuntimeBodyId);
            bodies.SetLinearAndAngularVelocity(id, ToJolt(linear), ToJolt(angular));
        }
    }

    void Physics3DWorld::Teleport(const u32 bodyId, const glm::vec3& position, const glm::quat& rotation) const
    {
        m_Impl->System.GetBodyInterface().SetPositionAndRotation(JPH::BodyID(bodyId), ToJolt(position),
                                                                 ToJolt(glm::normalize(rotation)),
                                                                 JPH::EActivation::Activate);
    }

    void Physics3DWorld::ApplyScaleChanges(Scene& scene)
    {
        std::vector<Entity> rescaled;
        scene.Each<Rigidbody3DComponent>([&rescaled](const Entity entity, const Rigidbody3DComponent& rigidbody)
        {
            if (rigidbody.HasRuntimeBody() && entity.GetWorldTransform().Scale != rigidbody.m_RuntimeScale)
                rescaled.push_back(entity);
        });

        for (const Entity entity : rescaled)
            RebuildBody(entity);
    }

    void Physics3DWorld::MoveKinematicBodies(Scene& scene) const
    {
        JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();

        scene.Each<Rigidbody3DComponent>([&bodies](const Entity entity, const Rigidbody3DComponent& rigidbody)
        {
            if (!rigidbody.HasRuntimeBody() || rigidbody.Type != Rigidbody3DComponent::BodyType::Kinematic) return;

            const TransformComponent world = entity.GetWorldTransform();
            bodies.MoveKinematic(JPH::BodyID(rigidbody.m_RuntimeBodyId), ToJolt(world.Position),
                                 ToJolt(glm::normalize(world.Rotation)), FixedTimestep);
        });
    }

    void Physics3DWorld::SyncTransforms(Scene& scene) const
    {
        const JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();
        std::vector<std::pair<u32, Entity>> moved;

        scene.Each<Rigidbody3DComponent>([&](const Entity entity, const Rigidbody3DComponent& rigidbody)
        {
            if (!rigidbody.HasRuntimeBody() || rigidbody.Type != Rigidbody3DComponent::BodyType::Dynamic) return;
            if (!bodies.IsActive(JPH::BodyID(rigidbody.m_RuntimeBodyId))) return;

            moved.emplace_back(Depth(entity), entity);
        });

        std::ranges::sort(moved, {}, &std::pair<u32, Entity>::first);

        for (const Entity entity : moved | std::views::values)
        {
            const JPH::BodyID id(entity.GetComponent<Rigidbody3DComponent>().m_RuntimeBodyId);

            JPH::RVec3 position;
            JPH::Quat rotation;
            bodies.GetPositionAndRotation(id, position, rotation);

            TransformComponent world = entity.GetWorldTransform();
            world.Position = ToGlm(position);
            world.Rotation = ToGlm(rotation);
            scene.SetWorldTransform(entity, world);
        }
    }

    void Physics3DWorld::Step(const f32 ts, Scene& scene)
    {
        ApplyScaleChanges(scene);

        m_Accumulator += ts;

        i32 steps = 0;
        while (m_Accumulator >= FixedTimestep && steps < MaxStepsPerFrame)
        {
            MoveKinematicBodies(scene);
            m_Impl->System.Update(FixedTimestep, 1, &m_Impl->Runtime.GetTempAllocator(),
                                  &m_Impl->Runtime.GetJobSystem());
            SyncTransforms(scene);

            m_Accumulator -= FixedTimestep;
            ++steps;
        }

        if (m_Accumulator >= FixedTimestep)
            m_Accumulator = 0.0f;
    }
}
