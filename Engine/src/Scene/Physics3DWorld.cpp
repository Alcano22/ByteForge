#include "Engine/Scene/Physics3DWorld.h"
#include "Engine/Scene/ColliderGeometry3D.h"
#include "Engine/Scene/Collider3DQueries.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneRuntime.h"
#include "Engine/Scene/ScenePhysics.h"
#include "Engine/Scene/RaycastHit3D.h"
#include "Engine/Core/Log.h"
#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/Model.h"
#include "Physics/JoltRuntime.h"

#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/GroupFilter.h>
#include <Jolt/Physics/Collision/PhysicsMaterial.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SubShapeIDPair.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>

#include <algorithm>
#include <mutex>
#include <numbers>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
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
            bool Sensor = false;
        };

        class ColliderMaterial final : public JPH::PhysicsMaterial
        {
        public:
            explicit ColliderMaterial(const PhysicsMaterial3D& material)
                : Material(material) {}

        public:
            PhysicsMaterial3D Material;
        };

        const PhysicsMaterial3D& MaterialOf(const JPH::Body& body, const JPH::SubShapeID& part)
        {
            static const PhysicsMaterial3D fallback;
            const auto* material = dynamic_cast<const ColliderMaterial*>(body.GetShape()->GetMaterial(part));
            return material != nullptr ? material->Material : fallback;
        }

        f32 Combine(const f32 a, const PhysicsCombine ruleA, const f32 b, const PhysicsCombine ruleB)
        {
            switch (std::max(ruleA, ruleB))
            {
                case PhysicsCombine::Average:  return (a + b) * 0.5f;
                case PhysicsCombine::Minimum:  return std::min(a, b);
                case PhysicsCombine::Multiply: return a * b;
                case PhysicsCombine::Maximum:  return std::max(a, b);
            }
            return (a + b) * 0.5f;
        }

        float CombineFriction(const JPH::Body& bodyA, const JPH::SubShapeID& partA,
                              const JPH::Body& bodyB, const JPH::SubShapeID& partB)
        {
            const PhysicsMaterial3D& a = MaterialOf(bodyA, partA);
            const PhysicsMaterial3D& b = MaterialOf(bodyB, partB);
            return Combine(a.Friction, a.FrictionCombine, b.Friction, b.FrictionCombine);
        }

        float CombineBounciness(const JPH::Body& bodyA, const JPH::SubShapeID& partA,
                                const JPH::Body& bodyB, const JPH::SubShapeID& partB)
        {
            const PhysicsMaterial3D& a = MaterialOf(bodyA, partA);
            const PhysicsMaterial3D& b = MaterialOf(bodyB, partB);
            return Combine(a.Bounciness, a.BounceCombine, b.Bounciness, b.BounceCombine);
        }

        JPH::RefConst<JPH::PhysicsMaterial> MakeMaterial(const Ref<PhysicsMaterial3DAsset>& collider,
                                                         const Ref<PhysicsMaterial3DAsset>& body)
        {
            const PhysicsMaterial3D material = collider ? collider->GetData()
                                             : body     ? body->GetData()
                                                        : PhysicsMaterial3D{};
            return new ColliderMaterial(material);
        }

        struct ShapeContext
        {
            Ref<PhysicsMaterial3DAsset> BodyMaterial;
            bool Static = true;
            std::string_view Name;
        };

        JPH::Ref<JPH::ConvexHullShapeSettings> MakeConvexHull(const UUID mesh, const glm::vec3& scale,
                                                              const std::string_view owner)
        {
            const Ref<const ModelMeshData> data = AssetManager::LoadMeshData(mesh);
            if (!data || data->Vertices.empty())
            {
                CORE_WARN("Physics3D: a convex collider of '{}' has no mesh", owner);
                return nullptr;
            }

            JPH::Array<JPH::Vec3> points;
            points.reserve(data->Vertices.size());
            for (const MeshVertex& vertex : data->Vertices)
                points.push_back(ToJolt(vertex.Position * scale));

            return new JPH::ConvexHullShapeSettings(points);
        }

        JPH::Ref<JPH::MeshShapeSettings> MakeMeshShape(const UUID mesh, const glm::vec3& scale,
                                                       const JPH::RefConst<JPH::PhysicsMaterial>& material,
                                                       const std::string_view owner)
        {
            const Ref<const ModelMeshData> data = AssetManager::LoadMeshData(mesh);
            if (!data || data->Indices.size() < 3)
            {
                CORE_WARN("Physics3D: the Mesh Collider of '{}' has no mesh with triangles", owner);
                return nullptr;
            }

            JPH::VertexList vertices;
            vertices.reserve(data->Vertices.size());
            for (const MeshVertex& vertex : data->Vertices)
            {
                const glm::vec3 position = vertex.Position * scale;
                vertices.push_back(JPH::Float3(position.x, position.y, position.z));
            }

            const bool mirrored = scale.x * scale.y * scale.z < 0.0f;

            JPH::IndexedTriangleList triangles;
            triangles.reserve(data->Indices.size() / 3);
            for (usize i = 0; i + 2 < data->Indices.size(); i += 3)
            {
                u32 b = data->Indices[i + 1];
                u32 c = data->Indices[i + 2];
                if (mirrored)
                    std::swap(b, c);
                triangles.push_back(JPH::IndexedTriangle(data->Indices[i], b, c, 0));
            }

            JPH::PhysicsMaterialList materials;
            materials.push_back(material);
            return new JPH::MeshShapeSettings(std::move(vertices), std::move(triangles), std::move(materials));
        }

        void AddEntityShapes(const Entity entity, const glm::vec3& scale, const glm::vec3& offset,
                             const glm::quat& turn, const ShapeContext& context, std::vector<ShapePart>& parts)
        {
            const JPH::uint64 collider = static_cast<u64>(entity.GetUUID());
            const auto add = [&](JPH::ShapeSettings* shape, const bool sensor, const glm::vec3& center,
                                 const glm::quat& rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f))
            {
                shape->mUserData = collider;
                parts.push_back({ shape, offset + turn * center, glm::normalize(turn * rotation), sensor });
            };

            if (const auto* box = entity.TryGetComponent<BoxCollider3DComponent>())
            {
                const BoxGeometry3D geometry = GetColliderGeometry(*box, scale);
                const f32 smallest = std::min({ geometry.HalfExtents.x, geometry.HalfExtents.y, geometry.HalfExtents.z });
                auto* shape = new JPH::BoxShapeSettings(ToJolt(geometry.HalfExtents),
                                                        std::min(JPH::cDefaultConvexRadius, smallest * 0.5f));
                shape->mMaterial = MakeMaterial(box->Material, context.BodyMaterial);
                add(shape, box->IsSensor, geometry.Center);
            }

            if (const auto* sphere = entity.TryGetComponent<SphereCollider3DComponent>())
            {
                const SphereGeometry3D geometry = GetColliderGeometry(*sphere, scale);
                auto* shape = new JPH::SphereShapeSettings(geometry.Radius);
                shape->mMaterial = MakeMaterial(sphere->Material, context.BodyMaterial);
                add(shape, sphere->IsSensor, geometry.Center);
            }

            if (const auto* capsule = entity.TryGetComponent<CapsuleCollider3DComponent>())
            {
                const CapsuleGeometry3D geometry = GetColliderGeometry(*capsule, scale);
                const JPH::RefConst<JPH::PhysicsMaterial> material = MakeMaterial(capsule->Material, context.BodyMaterial);
                if (geometry.HalfHeight <= 0.0f)
                {
                    auto* shape = new JPH::SphereShapeSettings(geometry.Radius);
                    shape->mMaterial = material;
                    add(shape, capsule->IsSensor, geometry.Center);
                } else
                {
                    auto* shape = new JPH::CapsuleShapeSettings(geometry.HalfHeight, geometry.Radius);
                    shape->mMaterial = material;
                    add(shape, capsule->IsSensor, geometry.Center, CapsuleRotation(geometry.Axis));
                }
            }

            if (const auto* hull = entity.TryGetComponent<ConvexHullCollider3DComponent>())
            {
                if (const JPH::Ref<JPH::ConvexHullShapeSettings> shape = MakeConvexHull(hull->Mesh, scale, context.Name))
                {
                    shape->mMaterial = MakeMaterial(hull->Material, context.BodyMaterial);
                    add(shape, hull->IsSensor, glm::vec3(0.0f));
                }
            }

            if (const auto* mesh = entity.TryGetComponent<MeshCollider3DComponent>())
            {
                const JPH::RefConst<JPH::PhysicsMaterial> material = MakeMaterial(mesh->Material, context.BodyMaterial);
                if (context.Static)
                {
                    if (const JPH::Ref<JPH::MeshShapeSettings> shape = MakeMeshShape(mesh->Mesh, scale, material, context.Name))
                        add(shape, mesh->IsSensor, glm::vec3(0.0f));
                } else
                {
                    CORE_WARN("Physics3D: the Mesh Collider of '{}' needs a static body, using the convex hull of "
                              "its mesh instead", context.Name);
                    if (const JPH::Ref<JPH::ConvexHullShapeSettings> shape = MakeConvexHull(mesh->Mesh, scale, context.Name))
                    {
                        shape->mMaterial = material;
                        add(shape, mesh->IsSensor, glm::vec3(0.0f));
                    }
                }
            }
        }

        void AddChildShapes(const Entity parent, const TransformComponent& body,
                            const ShapeContext& context, std::vector<ShapePart>& parts)
        {
            const glm::quat toBody = glm::conjugate(glm::normalize(body.Rotation));

            for (const Entity child : parent.GetChildren())
            {
                if (child.HasComponent<Rigidbody3DComponent>() || !child.IsActiveSelf()) continue;

                const TransformComponent world = child.GetWorldTransform();
                AddEntityShapes(child, world.Scale, toBody * (world.Position - body.Position),
                                glm::normalize(toBody * glm::normalize(world.Rotation)), context, parts);
                AddChildShapes(child, body, context, parts);
            }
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

        JPH::BodyID AddSensorBody(JPH::BodyInterface& bodies, const JPH::Shape* shape, const TransformComponent& world,
                                  const bool isStatic, const JPH::CollisionGroup& group, const JPH::uint64 owner)
        {
            const JPH::EMotionType motion = isStatic ? JPH::EMotionType::Static : JPH::EMotionType::Kinematic;
            JPH::BodyCreationSettings settings(shape, ToJolt(world.Position), ToJolt(glm::normalize(world.Rotation)),
                                               motion, isStatic ? NonMovingLayer : MovingLayer);
            settings.mIsSensor = true;
            settings.mCollideKinematicVsNonDynamic = true;
            settings.mUserData = owner;
            settings.mCollisionGroup = group;
            return bodies.CreateAndAddBody(settings, isStatic ? JPH::EActivation::DontActivate
                                                              : JPH::EActivation::Activate);
        }

        class QueryBodyFilter final : public JPH::BodyFilter
        {
        public:
            explicit QueryBodyFilter(const QueryFilter3D& filter)
                : m_Filter(filter) {}

            [[nodiscard]] bool ShouldCollideLocked(const JPH::Body& body) const override
            {
                if (body.IsSensor() && !m_Filter.HitTriggers)
                    return false;
                if (m_Filter.Ignore.IsSet() && body.GetUserData() == static_cast<u64>(m_Filter.Ignore))
                    return false;
                return (PhysicsLayers::ToBit(body.GetCollisionGroup().GetGroupID()) & m_Filter.LayerMask) != 0;
            }

        private:
            QueryFilter3D m_Filter;
        };

        class CharacterBodyFilter final : public JPH::BodyFilter
        {
        public:
            CharacterBodyFilter(const u32 layer, const u32 mask)
                : m_Layer(layer), m_Mask(mask) {}

            [[nodiscard]] bool ShouldCollideLocked(const JPH::Body& body) const override
            {
                if (body.IsSensor())
                    return false;

                const JPH::CollisionGroup& group = body.GetCollisionGroup();
                if (group.GetGroupFilter() == nullptr)
                    return true;

                return (PhysicsLayers::ToBit(group.GetGroupID()) & m_Mask) != 0 &&
                       (PhysicsLayers::ToBit(m_Layer) & group.GetSubGroupID()) != 0;
            }

        private:
            u32 m_Layer;
            u32 m_Mask;
        };

        QueryFilter3D ResolveFilter(QueryFilter3D filter, const Scene& scene)
        {
            if (filter.Ignore.IsSet())
            {
                if (const Entity owner = FindRigidbody3DOwner(scene.FindEntityByUUID(filter.Ignore)); owner.IsValid())
                    filter.Ignore = owner.GetUUID();
            }
            return filter;
        }

        JPH::RayCastSettings RaySettings()
        {
            JPH::RayCastSettings settings;
            settings.mTreatConvexAsSolid = false;
            return settings;
        }

        struct QueryShape
        {
            JPH::RefConst<JPH::Shape> Shape;
            glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
        };

        QueryShape MakeQueryShape(const QueryShape3D& query)
        {
            if (const auto* sphere = std::get_if<SphereQuery3D>(&query))
                return { new JPH::SphereShape(std::max(std::abs(sphere->Radius), MinColliderExtent)) };

            if (const auto* box = std::get_if<BoxQuery3D>(&query))
            {
                const glm::vec3 half = glm::max(glm::abs(box->HalfExtents), glm::vec3(MinColliderExtent));
                const f32 smallest = std::min({ half.x, half.y, half.z });
                return { new JPH::BoxShape(ToJolt(half), std::min(JPH::cDefaultConvexRadius, smallest * 0.5f)) };
            }

            const auto& capsule = std::get<CapsuleQuery3D>(query);
            const f32 radius = std::max(std::abs(capsule.Radius), MinColliderExtent);
            const f32 halfHeight = std::abs(capsule.Height) * 0.5f - radius;
            if (halfHeight <= 0.0f)
                return { new JPH::SphereShape(radius) };
            return { new JPH::CapsuleShape(halfHeight, radius), CapsuleRotation(capsule.Axis) };
        }

        RaycastHit3D MakeHit(const JPH::BodyLockInterface& locks, const JPH::BodyID& id, const JPH::SubShapeID& part,
                             const glm::vec3& point, const f32 distance, const std::optional<glm::vec3>& normal,
                             const Scene& scene)
        {
            RaycastHit3D hit;
            const JPH::BodyLockRead lock(locks, id);
            if (!lock.Succeeded()) return hit;

            const JPH::Body& body = lock.GetBody();
            hit.Hit = true;
            hit.HitEntity = scene.FindEntityByUUID(UUID(body.GetShape()->GetSubShapeUserData(part)));
            hit.Body = scene.FindEntityByUUID(UUID(body.GetUserData()));
            hit.Point = point;
            hit.Normal = normal ? *normal : ToGlm(body.GetWorldSpaceSurfaceNormal(part, ToJolt(point)));
            hit.Distance = distance;
            return hit;
        }

        struct ContactRecord
        {
            u64 ColliderA = 0;
            u64 ColliderB = 0;
            u64 BodyA = 0;
            u64 BodyB = 0;
            bool Sensor = false;
        };

        struct ContactKey
        {
            u64 Self = 0;
            u64 Other = 0;
            bool Sensor = false;

            bool operator==(const ContactKey&) const = default;
        };

        struct ContactKeyHash
        {
            usize operator()(const ContactKey& key) const
            {
                usize hash = std::hash<u64>{}(key.Self);
                hash ^= std::hash<u64>{}(key.Other) + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);
                return hash ^ static_cast<usize>(key.Sensor);
            }
        };

        struct ShapePairHash
        {
            usize operator()(const JPH::SubShapeIDPair& pair) const { return static_cast<usize>(pair.GetHash()); }
        };

        JPH::SubShapeIDPair Ordered(const JPH::SubShapeIDPair& pair)
        {
            if (pair.GetBody1ID() < pair.GetBody2ID())
                return pair;
            return { pair.GetBody2ID(), pair.GetSubShapeID2(), pair.GetBody1ID(), pair.GetSubShapeID1() };
        }

        template<typename Func>
        void ForEachReceiver(const ContactRecord& record, Func&& func)
        {
            func(ContactKey{ record.ColliderA, record.ColliderB, record.Sensor });
            func(ContactKey{ record.ColliderB, record.ColliderA, record.Sensor });
            if (record.BodyA != record.ColliderA)
                func(ContactKey{ record.BodyA, record.ColliderB, record.Sensor });
            if (record.BodyB != record.ColliderB)
                func(ContactKey{ record.BodyB, record.ColliderA, record.Sensor });
        }

        struct ContactChanges
        {
            std::vector<std::pair<JPH::SubShapeIDPair, ContactRecord>> Added;
            std::vector<JPH::SubShapeIDPair> Removed;
        };

        class ContactRecorder final : public JPH::ContactListener
        {
        public:
            JPH::ValidateResult OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg,
                                                  const JPH::CollideShapeResult&) override
            {
                return a.GetUserData() == b.GetUserData() ? JPH::ValidateResult::RejectAllContactsForThisBodyPair
                                                          : JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
            }

            void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold,
                                JPH::ContactSettings&) override
            {
                if (a.GetUserData() == b.GetUserData()) return;

                const ContactRecord record{
                    .ColliderA = a.GetShape()->GetSubShapeUserData(manifold.mSubShapeID1),
                    .ColliderB = b.GetShape()->GetSubShapeUserData(manifold.mSubShapeID2),
                    .BodyA     = a.GetUserData(),
                    .BodyB     = b.GetUserData(),
                    .Sensor    = a.IsSensor() || b.IsSensor()
                };
                const JPH::SubShapeIDPair pair = Ordered({ a.GetID(), manifold.mSubShapeID1,
                                                           b.GetID(), manifold.mSubShapeID2 });

                const std::scoped_lock lock(m_Mutex);
                m_Changes.Added.emplace_back(pair, record);
            }

            void OnContactRemoved(const JPH::SubShapeIDPair& pair) override
            {
                const std::scoped_lock lock(m_Mutex);
                m_Changes.Removed.push_back(Ordered(pair));
            }

            [[nodiscard]] ContactChanges Take()
            {
                const std::scoped_lock lock(m_Mutex);
                return std::exchange(m_Changes, {});
            }

        private:
            std::mutex m_Mutex;
            ContactChanges m_Changes;
        };

        void WakeBodiesIn(JPH::BodyInterface& bodies, JPH::AABox bounds)
        {
            constexpr f32 WakeMargin = 0.05f;
            bounds.ExpandBy(JPH::Vec3::sReplicate(WakeMargin));
            bodies.ActivateBodiesInAABox(bounds, {}, {});
        }
    }

    struct Physics3DWorld::Impl
    {
        JoltRuntime& Runtime = JoltRuntime::Get();

        BroadPhaseLayers BroadPhase;
        ObjectVsBroadPhase ObjectVsBroadPhaseFilter;
        ObjectPairs ObjectPairFilter;
        JPH::Ref<LayerGroupFilter> Layers = new LayerGroupFilter();

        ContactRecorder Contacts;
        std::unordered_map<JPH::SubShapeIDPair, ContactRecord, ShapePairHash> ActiveContacts;
        std::unordered_map<JPH::SubShapeIDPair, u32, ShapePairHash> SleepingContacts;
        std::unordered_map<ContactKey, u32, ContactKeyHash> Touching;

        JPH::PhysicsSystem System;

        std::unordered_map<entt::entity, JPH::Ref<JPH::CharacterVirtual>> Characters;
    };

    Physics3DWorld::Physics3DWorld()
        : m_Impl(MakeScope<Impl>())
    {
        m_Impl->System.Init(MaxBodies, 0, MaxBodyPairs, MaxContactConstraints,
                            m_Impl->BroadPhase, m_Impl->ObjectVsBroadPhaseFilter, m_Impl->ObjectPairFilter);
        m_Impl->System.SetCombineFriction(CombineFriction);
        m_Impl->System.SetCombineRestitution(CombineBounciness);
        m_Impl->System.SetContactListener(&m_Impl->Contacts);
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

        JPH::EMotionType motion = ToMotionType(rigidbody.Type);
        const JPH::EAllowedDOFs dofs = AllowedDOFs(rigidbody);
        if (motion == JPH::EMotionType::Dynamic && dofs == JPH::EAllowedDOFs::None)
            motion = JPH::EMotionType::Static;

        const ShapeContext context{
            .BodyMaterial = rigidbody.Material,
            .Static       = motion == JPH::EMotionType::Static,
            .Name         = name
        };

        std::vector<ShapePart> parts;
        AddEntityShapes(entity, world.Scale, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), context, parts);
        AddChildShapes(entity, world, context, parts);

        if (parts.empty())
        {
            rigidbody.m_RuntimeFailed = true;
            CORE_WARN("Physics3D: '{}' has a Rigidbody 3D but no 3D collider on it or its children, "
                      "it takes no part in physics", name);
            return;
        }

        std::vector<ShapePart> solid;
        std::vector<ShapePart> sensors;
        for (ShapePart& part : parts)
            (part.Sensor ? sensors : solid).push_back(std::move(part));

        const bool sensorOnly = solid.empty();

        const JPH::ShapeSettings::ShapeResult shape = BuildShape(sensorOnly ? sensors : solid);
        if (shape.HasError())
        {
            rigidbody.m_RuntimeFailed = true;
            CORE_WARN("Physics3D: the colliders of '{}' are invalid: {}", name, shape.GetError().c_str());
            return;
        }

        const JPH::uint64 owner = static_cast<u64>(entity.GetUUID());
        const JPH::CollisionGroup group(m_Impl->Layers, rigidbody.Layer, rigidbody.CollisionMask);

        JPH::BodyCreationSettings settings(shape.Get(), ToJolt(world.Position), ToJolt(glm::normalize(world.Rotation)),
                                           motion, motion == JPH::EMotionType::Static ? NonMovingLayer : MovingLayer);
        settings.mUserData = owner;
        settings.mCollisionGroup = group;
        settings.mIsSensor = sensorOnly;
        settings.mCollideKinematicVsNonDynamic = sensorOnly;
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

        if (sensorOnly || sensors.empty()) return;

        const JPH::ShapeSettings::ShapeResult sensorShape = BuildShape(sensors);
        if (sensorShape.HasError())
        {
            CORE_WARN("Physics3D: the sensor colliders of '{}' are invalid: {}", name, sensorShape.GetError().c_str());
            return;
        }

        const JPH::BodyID sensorId = AddSensorBody(bodies, sensorShape.Get(), world,
                                                   motion == JPH::EMotionType::Static, group, owner);
        if (sensorId.IsInvalid())
            CORE_ERROR("Physics3D: no room for the sensors of '{}'", name);
        else
            rigidbody.m_RuntimeSensorId = sensorId.GetIndexAndSequenceNumber();
    }

    void Physics3DWorld::DestroyBody(Rigidbody3DComponent& rigidbody) const
    {
        if (!rigidbody.HasRuntimeBody()) return;

        JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();
        const JPH::BodyID id(rigidbody.m_RuntimeBodyId);
        const JPH::AABox bounds = bodies.GetTransformedShape(id).GetWorldSpaceBounds();
        bodies.RemoveBody(id);
        bodies.DestroyBody(id);

        if (rigidbody.m_RuntimeSensorId != Rigidbody3DComponent::InvalidBodyId)
        {
            const JPH::BodyID sensor(rigidbody.m_RuntimeSensorId);
            bodies.RemoveBody(sensor);
            bodies.DestroyBody(sensor);
            rigidbody.m_RuntimeSensorId = Rigidbody3DComponent::InvalidBodyId;
        }

        rigidbody.m_RuntimeBodyId = Rigidbody3DComponent::InvalidBodyId;
        rigidbody.m_RuntimeWorld = nullptr;

        WakeBodiesIn(bodies, bounds);
    }

    void Physics3DWorld::OnRigidbodyDestroyed(entt::registry& registry, const entt::entity handle)
    {
        DestroyBody(registry.get<Rigidbody3DComponent>(handle));
    }

    void Physics3DWorld::EnsureBodiesCreated(Scene& scene)
    {
        scene.Each<Rigidbody3DComponent>([this](const Entity entity, Rigidbody3DComponent&)
        {
            if (entity.IsActiveInHierarchy())
                CreateBody(entity);
        });
        scene.Each<CharacterController3DComponent>([this](const Entity entity, CharacterController3DComponent&)
        {
            if (entity.IsActiveInHierarchy())
                CreateCharacter(entity);
        });
    }

    void Physics3DWorld::EnsureBodyCreated(const Entity entity)
    {
        if (!entity.IsActiveInHierarchy()) return;

        if (entity.HasComponent<Rigidbody3DComponent>())
            CreateBody(entity);
        if (entity.HasComponent<CharacterController3DComponent>())
            CreateCharacter(entity);
    }

    void Physics3DWorld::RebuildBody(const Entity entity)
    {
        const Entity owner = FindRigidbody3DOwner(entity);
        if (!owner.IsValid()) return;

        auto& rigidbody = owner.GetComponent<Rigidbody3DComponent>();
        JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();

        glm::vec3 linear{ 0.0f };
        glm::vec3 angular{ 0.0f };
        if (rigidbody.HasRuntimeBody())
        {
            const JPH::BodyID id(rigidbody.m_RuntimeBodyId);
            linear = ToGlm(bodies.GetLinearVelocity(id));
            angular = ToGlm(bodies.GetAngularVelocity(id));
            DestroyBody(rigidbody);
        }

        rigidbody.m_RuntimeFailed = false;
        if (!owner.IsActiveInHierarchy()) return;

        CreateBody(owner);

        if (rigidbody.HasRuntimeBody() && rigidbody.Type == Rigidbody3DComponent::BodyType::Dynamic)
        {
            const JPH::BodyID id(rigidbody.m_RuntimeBodyId);
            bodies.SetLinearAndAngularVelocity(id, ToJolt(linear), ToJolt(angular));
        }
    }

    void Physics3DWorld::RebuildParentBody(const Entity entity)
    {
        if (entity.HasComponent<Rigidbody3DComponent>() || !HasBodyCollider3D(entity)) return;

        const Entity owner = FindRigidbody3DOwner(entity);
        if (!owner.IsValid() || !owner.IsActiveInHierarchy()) return;

        const auto& rigidbody = owner.GetComponent<Rigidbody3DComponent>();
        if (rigidbody.HasRuntimeBody() || rigidbody.m_RuntimeFailed)
            RebuildBody(owner);
    }

    void Physics3DWorld::ReleaseInactive(const Entity entity)
    {
        if (auto* rigidbody = entity.TryGetComponent<Rigidbody3DComponent>())
        {
            DestroyBody(*rigidbody);
            rigidbody->m_RuntimeFailed = false;
        }

        if (auto* controller = entity.TryGetComponent<CharacterController3DComponent>())
        {
            m_Impl->Characters.erase(entity.GetHandle());
            controller->m_RuntimeWorld = nullptr;
            controller->m_RuntimeFailed = false;
            controller->m_Grounded = false;
            controller->m_Velocity = glm::vec3(0.0f);
            controller->m_CollisionFlags = CollisionFlags3D::None;
            controller->m_PendingHits.clear();
        }
    }

    void Physics3DWorld::Teleport(const Rigidbody3DComponent& rigidbody,
                                  const glm::vec3& position, const glm::quat& rotation) const
    {
        JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();
        const JPH::BodyID id(rigidbody.m_RuntimeBodyId);
        const JPH::Quat turn = ToJolt(glm::normalize(rotation));

        JPH::RVec3 oldPosition;
        JPH::Quat oldTurn;
        bodies.GetPositionAndRotation(id, oldPosition, oldTurn);
        const JPH::AABox oldBounds = bodies.GetTransformedShape(id).GetWorldSpaceBounds();

        bodies.SetPositionAndRotation(id, ToJolt(position), turn, JPH::EActivation::Activate);
        if (rigidbody.m_RuntimeSensorId != Rigidbody3DComponent::InvalidBodyId)
        {
            bodies.SetPositionAndRotation(JPH::BodyID(rigidbody.m_RuntimeSensorId), ToJolt(position), turn,
                                          JPH::EActivation::Activate);
        }

        if (!oldPosition.IsClose(ToJolt(position)) || !oldTurn.IsClose(turn))
            WakeBodiesIn(bodies, oldBounds);
    }

    glm::vec3 Physics3DWorld::GetLinearVelocity(const Rigidbody3DComponent& rigidbody) const
    {
        return ToGlm(m_Impl->System.GetBodyInterface().GetLinearVelocity(JPH::BodyID(rigidbody.m_RuntimeBodyId)));
    }

    void Physics3DWorld::SetLinearVelocity(const Rigidbody3DComponent& rigidbody, const glm::vec3& velocity) const
    {
        m_Impl->System.GetBodyInterface().SetLinearVelocity(JPH::BodyID(rigidbody.m_RuntimeBodyId), ToJolt(velocity));
    }

    glm::vec3 Physics3DWorld::GetAngularVelocity(const Rigidbody3DComponent& rigidbody) const
    {
        return ToGlm(m_Impl->System.GetBodyInterface().GetAngularVelocity(JPH::BodyID(rigidbody.m_RuntimeBodyId)));
    }

    void Physics3DWorld::SetAngularVelocity(const Rigidbody3DComponent& rigidbody, const glm::vec3& velocity) const
    {
        m_Impl->System.GetBodyInterface().SetAngularVelocity(JPH::BodyID(rigidbody.m_RuntimeBodyId), ToJolt(velocity));
    }

    void Physics3DWorld::AddForce(const Rigidbody3DComponent& rigidbody, const glm::vec3& force) const
    {
        m_Impl->System.GetBodyInterface().AddForce(JPH::BodyID(rigidbody.m_RuntimeBodyId), ToJolt(force));
    }

    void Physics3DWorld::AddForceAtPosition(const Rigidbody3DComponent& rigidbody, const glm::vec3& force,
                                            const glm::vec3& position) const
    {
        m_Impl->System.GetBodyInterface().AddForce(JPH::BodyID(rigidbody.m_RuntimeBodyId), ToJolt(force),
                                                   ToJolt(position));
    }

    void Physics3DWorld::AddImpulse(const Rigidbody3DComponent& rigidbody, const glm::vec3& impulse) const
    {
        m_Impl->System.GetBodyInterface().AddImpulse(JPH::BodyID(rigidbody.m_RuntimeBodyId), ToJolt(impulse));
    }

    void Physics3DWorld::AddTorque(const Rigidbody3DComponent& rigidbody, const glm::vec3& torque) const
    {
        m_Impl->System.GetBodyInterface().AddTorque(JPH::BodyID(rigidbody.m_RuntimeBodyId), ToJolt(torque));
    }

    void Physics3DWorld::CreateCharacter(const Entity entity)
    {
        auto& controller = entity.GetComponent<CharacterController3DComponent>();
        if (controller.HasRuntimeCharacter() || controller.m_RuntimeFailed) return;

        const std::string& name = entity.GetComponent<TagComponent>().Tag;
        if (entity.HasComponent<Rigidbody3DComponent>())
        {
            controller.m_RuntimeFailed = true;
            CORE_WARN("Physics3D: '{}' has a Character Controller 3D and a Rigidbody 3D, the controller is skipped", name);
            return;
        }

        const TransformComponent world = entity.GetWorldTransform();
        const CharacterGeometry3D geometry = GetControllerGeometry(controller, world.Scale);
        const JPH::uint64 owner = static_cast<u64>(entity.GetUUID());

        const JPH::Ref<JPH::Shape> leaf = geometry.HalfHeight > 0.0f
            ? JPH::Ref<JPH::Shape>(new JPH::CapsuleShape(geometry.HalfHeight, geometry.Radius))
            : JPH::Ref<JPH::Shape>(new JPH::SphereShape(geometry.Radius));
        leaf->SetUserData(owner);

        const JPH::RefConst<JPH::Shape> shape = geometry.Center == glm::vec3(0.0f)
            ? JPH::RefConst<JPH::Shape>(leaf)
            : JPH::RefConst<JPH::Shape>(new JPH::RotatedTranslatedShape(ToJolt(geometry.Center),
                                                                        JPH::Quat::sIdentity(), leaf));

        const f32 slope = glm::radians(std::clamp(controller.SlopeLimit, 0.0f, 89.0f));

        const JPH::Ref<JPH::CharacterVirtualSettings> settings = new JPH::CharacterVirtualSettings();
        settings->mShape = shape;
        settings->mInnerBodyShape = shape;
        settings->mInnerBodyLayer = MovingLayer;
        settings->mUp = JPH::Vec3::sAxisY();
        settings->mMaxSlopeAngle = slope;
        settings->mMass = std::max(controller.Mass, CharacterController3DComponent::MinMass);
        settings->mMaxStrength = std::max(controller.PushStrength, 0.0f);
        settings->mCharacterPadding = std::max(controller.SkinWidth, 0.001f);
        settings->mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -(geometry.Center.y - geometry.HalfHeight));
        settings->mEnhancedInternalEdgeRemoval = true;

        const JPH::Ref<JPH::CharacterVirtual> character = new JPH::CharacterVirtual(
            settings, ToJolt(world.Position), JPH::Quat::sIdentity(), owner, &m_Impl->System);

        if (const JPH::BodyID inner = character->GetInnerBodyID(); !inner.IsInvalid())
        {
            JPH::BodyLockWrite lock(m_Impl->System.GetBodyLockInterface(), inner);
            if (lock.Succeeded())
            {
                lock.GetBody().SetUserData(owner);
                lock.GetBody().SetCollisionGroup(
                    JPH::CollisionGroup(m_Impl->Layers, controller.Layer, controller.CollisionMask));
            }
        }

        m_Impl->Characters[entity.GetHandle()] = character;
        controller.m_RuntimeWorld = this;
    }

    void Physics3DWorld::MoveCharacter(const Entity entity, const glm::vec3& displacement, const f32 deltaTime)
    {
        const auto it = m_Impl->Characters.find(entity.GetHandle());
        if (it == m_Impl->Characters.end()) return;

        JPH::CharacterVirtual& character = *it->second;
        auto& controller = entity.GetComponent<CharacterController3DComponent>();
        const f32 dt = deltaTime > 0.0f ? deltaTime : ScenePhysics::FixedTimestep;

        glm::vec3 move = displacement;
        f32 turn = 0.0f;
        if (character.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround)
        {
            move += ToGlm(character.GetGroundVelocity()) * dt;
            turn = m_Impl->System.GetBodyInterface().GetAngularVelocity(character.GetGroundBodyID()).GetY() * dt;
        }

        const glm::vec3 start = ToGlm(character.GetPosition());
        character.SetLinearVelocity(ToJolt(move / dt));

        const f32 step = std::max(controller.StepOffset, 0.0f);
        JPH::CharacterVirtual::ExtendedUpdateSettings update;
        update.mWalkStairsStepUp = JPH::Vec3(0.0f, step, 0.0f);
        update.mStickToFloorStepDown = JPH::Vec3(0.0f, -step, 0.0f);

        const CharacterBodyFilter bodies(controller.Layer, controller.CollisionMask);
        character.ExtendedUpdate(dt, m_Impl->System.GetGravity(), update, {}, {}, bodies, {},
                                 m_Impl->Runtime.GetTempAllocator());

        const glm::vec3 end = ToGlm(character.GetPosition());
        controller.m_Velocity = (end - start) / dt;
        controller.m_Grounded = character.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
        controller.m_GroundNormal = character.IsSupported() ? ToGlm(character.GetGroundNormal())
                                                            : glm::vec3(0.0f, 1.0f, 0.0f);

        const f32 walkable = std::cos(glm::radians(std::clamp(controller.SlopeLimit, 0.0f, 89.0f)));
        const f32 length = glm::length(displacement);
        const glm::vec3 direction = length > 0.0f ? displacement / length : glm::vec3(0.0f);

        u8 flags = CollisionFlags3D::None;
        std::vector<UUID> reported;
        for (const JPH::CharacterContact& contact : character.GetActiveContacts())
        {
            if (!contact.mHadCollision || contact.mWasDiscarded || contact.mBodyB.IsInvalid()) continue;

            const f32 up = contact.mContactNormal.GetY();
            if (up >= walkable)
                flags = static_cast<u8>(flags | CollisionFlags3D::Below);
            else if (up <= -0.5f)
                flags = static_cast<u8>(flags | CollisionFlags3D::Above);
            else
                flags = static_cast<u8>(flags | CollisionFlags3D::Sides);

            JPH::uint64 collider = contact.mUserData;
            {
                const JPH::BodyLockRead lock(m_Impl->System.GetBodyLockInterface(), contact.mBodyB);
                if (lock.Succeeded())
                    collider = lock.GetBody().GetShape()->GetSubShapeUserData(contact.mSubShapeIDB);
            }

            const UUID colliderId(collider);
            if (std::ranges::find(reported, colliderId) != reported.end()) continue;
            reported.push_back(colliderId);

            controller.m_PendingHits.push_back({
                .Collider      = colliderId,
                .Body          = UUID(contact.mUserData),
                .Point         = ToGlm(contact.mPosition),
                .Normal        = ToGlm(contact.mSurfaceNormal),
                .MoveDirection = direction
            });
        }
        controller.m_CollisionFlags = flags;

        TransformComponent world = entity.GetWorldTransform();
        world.Position = end;
        if (turn != 0.0f)
            world.Rotation = glm::angleAxis(turn, glm::vec3(0.0f, 1.0f, 0.0f)) * world.Rotation;
        entity.SetWorldTransform(world);
    }

    void Physics3DWorld::TeleportCharacter(const Entity entity, const glm::vec3& position)
    {
        if (const auto it = m_Impl->Characters.find(entity.GetHandle()); it != m_Impl->Characters.end())
        {
            it->second->SetPosition(ToJolt(position));
            it->second->SetLinearVelocity(JPH::Vec3::sZero());
        }
    }

    void Physics3DWorld::RebuildCharacter(const Entity entity)
    {
        auto* controller = entity.TryGetComponent<CharacterController3DComponent>();
        if (controller == nullptr) return;

        m_Impl->Characters.erase(entity.GetHandle());
        controller->m_RuntimeWorld = nullptr;
        controller->m_RuntimeFailed = false;
        if (entity.IsActiveInHierarchy())
            CreateCharacter(entity);
    }

    void Physics3DWorld::OnCharacterDestroyed(entt::registry&, const entt::entity handle)
    {
        m_Impl->Characters.erase(handle);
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

    void Physics3DWorld::MoveKinematicBodies(Scene& scene, const f32 ts) const
    {
        JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();

        scene.Each<Rigidbody3DComponent>([&bodies, ts](const Entity entity, const Rigidbody3DComponent& rigidbody)
        {
            if (!rigidbody.HasRuntimeBody() || rigidbody.Type != Rigidbody3DComponent::BodyType::Kinematic) return;

            const TransformComponent world = entity.GetWorldTransform();
            bodies.MoveKinematic(JPH::BodyID(rigidbody.m_RuntimeBodyId), ToJolt(world.Position),
                                 ToJolt(glm::normalize(world.Rotation)), ts);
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

            const auto& local = entity.GetComponent<TransformComponent>();
            const TransformComponent previous = local;
            scene.SetWorldTransform(entity, world);
            scene.GetPhysics().GetInterpolation().Record(entity.GetHandle(), previous, local);
        }
    }

    void Physics3DWorld::SyncSensorBodies(Scene& scene) const
    {
        JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();

        scene.Each<Rigidbody3DComponent>([&bodies](const Entity, const Rigidbody3DComponent& rigidbody)
        {
            if (rigidbody.m_RuntimeSensorId == Rigidbody3DComponent::InvalidBodyId) return;
            if (rigidbody.Type == Rigidbody3DComponent::BodyType::Static) return;

            JPH::RVec3 position;
            JPH::Quat rotation;
            bodies.GetPositionAndRotation(JPH::BodyID(rigidbody.m_RuntimeBodyId), position, rotation);
            bodies.SetPositionAndRotationWhenChanged(JPH::BodyID(rigidbody.m_RuntimeSensorId), position, rotation,
                                                     JPH::EActivation::Activate);
        });
    }

    void Physics3DWorld::DispatchContactEvents(const Scene& scene)
    {
        const ContactChanges changes = m_Impl->Contacts.Take();

        std::unordered_map<ContactKey, u32, ContactKeyHash> before;
        std::vector<ContactKey> touched;

        const auto adjust = [&](const ContactRecord& record, const bool added)
        {
            ForEachReceiver(record, [&](const ContactKey& key)
            {
                u32& count = m_Impl->Touching[key];
                if (before.try_emplace(key, count).second)
                    touched.push_back(key);

                if (added)
                    ++count;
                else if (count > 0)
                    --count;
            });
        };

        const JPH::BodyInterface& bodies = m_Impl->System.GetBodyInterface();
        const auto exists = [&bodies](const JPH::SubShapeIDPair& pair)
        {
            return bodies.IsAdded(pair.GetBody1ID()) && bodies.IsAdded(pair.GetBody2ID());
        };
        const auto isAwake = [&bodies](const JPH::SubShapeIDPair& pair)
        {
            return bodies.IsActive(pair.GetBody1ID()) || bodies.IsActive(pair.GetBody2ID());
        };
        const auto release = [&](const JPH::SubShapeIDPair& pair)
        {
            if (const auto it = m_Impl->ActiveContacts.find(pair); it != m_Impl->ActiveContacts.end())
            {
                adjust(it->second, false);
                m_Impl->ActiveContacts.erase(it);
            }
        };

        for (const auto& [pair, record] : changes.Added)
        {
            m_Impl->SleepingContacts.erase(pair);

            if (m_Impl->ActiveContacts.try_emplace(pair, record).second)
                adjust(record, true);
        }

        for (const JPH::SubShapeIDPair& pair : changes.Removed)
        {
            if (!exists(pair) || isAwake(pair))
                release(pair);
            else if (m_Impl->ActiveContacts.contains(pair))
                m_Impl->SleepingContacts.try_emplace(pair, 0u);
        }

        std::vector<JPH::SubShapeIDPair> ended;
        for (auto& [pair, awakeSteps] : m_Impl->SleepingContacts)
        {
            if (!exists(pair))
                ended.push_back(pair);
            else if (!isAwake(pair))
                awakeSteps = 0;
            else if (++awakeSteps > 1)
                ended.push_back(pair);
        }

        for (const JPH::SubShapeIDPair& pair : ended)
        {
            m_Impl->SleepingContacts.erase(pair);
            release(pair);
        }

        for (const ContactKey& key : touched)
        {
            const auto it = m_Impl->Touching.find(key);
            const u32 now = it->second;
            if (now == 0)
                m_Impl->Touching.erase(it);

            const bool wasTouching = before.at(key) > 0;
            if (wasTouching == (now > 0)) continue;

            const Entity self = scene.FindEntityByUUID(UUID(key.Self));
            const Entity other = scene.FindEntityByUUID(UUID(key.Other));
            if (!self.IsValid() || !other.IsValid()) continue;

            if (key.Sensor)
                SceneRuntime::DispatchSensorEvent(self, other, now > 0);
            else
                SceneRuntime::DispatchCollisionEvent(self, other, now > 0);
        }
    }

    void Physics3DWorld::Step(const f32 ts, Scene& scene)
    {
        ApplyScaleChanges(scene);

        MoveKinematicBodies(scene, ts);
        m_Impl->System.Update(ts, 1, &m_Impl->Runtime.GetTempAllocator(), &m_Impl->Runtime.GetJobSystem());
        SyncTransforms(scene);
        SyncSensorBodies(scene);
        DispatchContactEvents(scene);
    }

    RaycastHit3D Physics3DWorld::Raycast(const glm::vec3& origin, const glm::vec3& direction, const f32 maxDistance,
                                         const Scene& scene, const QueryFilter3D& filter) const
    {
        const f32 length = glm::length(direction);
        if (!(length > 0.0f) || !(maxDistance > 0.0f))
            return {};

        const JPH::RRayCast ray{ ToJolt(origin), ToJolt(direction / length * maxDistance) };
        const QueryBodyFilter bodies(ResolveFilter(filter, scene));

        JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> collector;
        m_Impl->System.GetNarrowPhaseQuery().CastRay(ray, RaySettings(), collector, {}, {}, bodies);
        if (!collector.HadHit())
            return {};

        const JPH::RayCastResult& hit = collector.mHit;
        return MakeHit(m_Impl->System.GetBodyLockInterface(), hit.mBodyID, hit.mSubShapeID2,
                       ToGlm(ray.GetPointOnRay(hit.mFraction)), hit.mFraction * maxDistance, std::nullopt, scene);
    }

    std::vector<RaycastHit3D> Physics3DWorld::RaycastAll(const glm::vec3& origin, const glm::vec3& direction,
                                                         const f32 maxDistance, const Scene& scene,
                                                         const QueryFilter3D& filter)
    {
        std::vector<RaycastHit3D> result;
        const f32 length = glm::length(direction);
        if (!(length > 0.0f) || !(maxDistance > 0.0f))
            return result;

        const JPH::RRayCast ray{ ToJolt(origin), ToJolt(direction / length * maxDistance) };
        const QueryBodyFilter bodies(ResolveFilter(filter, scene));

        JPH::AllHitCollisionCollector<JPH::CastRayCollector> collector;
        m_Impl->System.GetNarrowPhaseQuery().CastRay(ray, RaySettings(), collector, {}, {}, bodies);
        collector.Sort();

        result.reserve(collector.mHits.size());
        for (const JPH::RayCastResult& hit : collector.mHits)
        {
            RaycastHit3D entry = MakeHit(m_Impl->System.GetBodyLockInterface(), hit.mBodyID, hit.mSubShapeID2,
                                         ToGlm(ray.GetPointOnRay(hit.mFraction)), hit.mFraction * maxDistance,
                                         std::nullopt, scene);
            if (entry)
                result.push_back(entry);
        }
        return result;
    }

    RaycastHit3D Physics3DWorld::ShapeCast(const QueryShape3D& shape, const glm::vec3& origin,
                                           const glm::quat& rotation, const glm::vec3& direction,
                                           const f32 maxDistance, const Scene& scene,
                                           const QueryFilter3D& filter) const
    {
        const f32 length = glm::length(direction);
        if (!(length > 0.0f) || !(maxDistance >= 0.0f))
            return {};

        const QueryShape query = MakeQueryShape(shape);
        const JPH::RMat44 transform = JPH::RMat44::sRotationTranslation(
            ToJolt(glm::normalize(glm::normalize(rotation) * query.Rotation)), ToJolt(origin));
        const JPH::RShapeCast cast = JPH::RShapeCast::sFromWorldTransform(
            query.Shape.GetPtr(), JPH::Vec3::sReplicate(1.0f), transform, ToJolt(direction / length * maxDistance));
        const QueryBodyFilter bodies(ResolveFilter(filter, scene));

        JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
        m_Impl->System.GetNarrowPhaseQuery().CastShape(cast, JPH::ShapeCastSettings(), ToJolt(origin), collector,
                                                       {}, {}, bodies);
        if (!collector.HadHit())
            return {};

        const JPH::ShapeCastResult& hit = collector.mHit;
        const glm::vec3 normal = -ToGlm(hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero()));
        return MakeHit(m_Impl->System.GetBodyLockInterface(), hit.mBodyID2, hit.mSubShapeID2,
                       origin + ToGlm(hit.mContactPointOn2), hit.mFraction * maxDistance, normal, scene);
    }

    std::vector<Entity> Physics3DWorld::Overlap(const QueryShape3D& shape, const glm::vec3& position,
                                                const glm::quat& rotation, const Scene& scene,
                                                const QueryFilter3D& filter) const
    {
        const QueryShape query = MakeQueryShape(shape);
        const JPH::RMat44 transform = JPH::RMat44::sRotationTranslation(
            ToJolt(glm::normalize(glm::normalize(rotation) * query.Rotation)), ToJolt(position));
        const QueryBodyFilter bodies(ResolveFilter(filter, scene));

        JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> collector;
        m_Impl->System.GetNarrowPhaseQuery().CollideShape(query.Shape.GetPtr(), JPH::Vec3::sReplicate(1.0f), transform,
                                                          JPH::CollideShapeSettings(), JPH::RVec3::sZero(), collector,
                                                          {}, {}, bodies);

        std::vector<Entity> result;
        for (const JPH::CollideShapeResult& hit : collector.mHits)
        {
            const JPH::BodyLockRead lock(m_Impl->System.GetBodyLockInterface(), hit.mBodyID2);
            if (!lock.Succeeded()) continue;

            const Entity entity = scene.FindEntityByUUID(
                UUID(lock.GetBody().GetShape()->GetSubShapeUserData(hit.mSubShapeID2)));
            if (entity.IsValid() && std::ranges::find(result, entity) == result.end())
                result.push_back(entity);
        }
        return result;
    }
}
