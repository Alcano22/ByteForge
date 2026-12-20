#include "Scripting/API/ColliderAPI.h"
#include "Engine/Scripting/API/ScriptAPI.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/ScenePhysics.h"

#include <algorithm>
#include <cmath>
#include <type_traits>

namespace ByteForge
{
    namespace Detail
    {
        inline constexpr auto ColliderAxisValues = ReflectScriptEnumValues<ColliderAxis>();
    }

    template<>
    struct ScriptEnumOf<ColliderAxis>
    {
        static constexpr ScriptEnum Value{ "Collider Axis", Detail::ColliderAxisValues };
    };

    namespace
    {
        using Box2D     = BoxCollider2DComponent;
        using Circle2D  = CircleCollider2DComponent;
        using Box3D     = BoxCollider3DComponent;
        using Sphere3D  = SphereCollider3DComponent;
        using Capsule3D = CapsuleCollider3DComponent;
        using Hull3D    = ConvexHullCollider3DComponent;
        using Mesh3D    = MeshCollider3DComponent;

        constexpr f32 MinExtent = 0.01f;

        template<typename>
        struct FieldOf;

        template<typename C, typename V>
        struct FieldOf<V C::*>
        {
            using Component = C;
            using Value = V;
        };

        template<auto Field>
        using ComponentOf = typename FieldOf<decltype(Field)>::Component;

        template<auto Field>
        using ValueOf = typename FieldOf<decltype(Field)>::Value;

        f32 RequireFinite(const f32 value)
        {
            if (!std::isfinite(value))
                throw ScriptError("Collider values must be finite numbers");
            return value;
        }

        f32 ClampExtent(const f32 value) { return std::max(RequireFinite(value), MinExtent); }
        f32 ClampDensity(const f32 value) { return std::max(RequireFinite(value), 0.0f); }

        glm::vec2 CheckOffset2D(const glm::vec2& value) { return { RequireFinite(value.x), RequireFinite(value.y) }; }
        glm::vec2 ClampSize2D(const glm::vec2& value) { return { ClampExtent(value.x), ClampExtent(value.y) }; }

        glm::vec3 CheckOffset3D(const glm::vec3& value)
        {
            return { RequireFinite(value.x), RequireFinite(value.y), RequireFinite(value.z) };
        }

        glm::vec3 ClampSize3D(const glm::vec3& value)
        {
            return { ClampExtent(value.x), ClampExtent(value.y), ClampExtent(value.z) };
        }

        void Changed(const ScriptCallContext& context, const EntityRef entity)
        {
            context.RequireScene().GetPhysics().OnCollidersChanged(context.Resolve(entity));
        }

        template<typename T>
        bool HasCollider(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<T>();
        }

        template<auto Field>
        ValueOf<Field> GetField(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<ComponentOf<Field>>(entity).*Field;
        }

        template<auto Field, auto Clean = nullptr>
        void SetField(const ScriptCallContext& context, const EntityRef entity, const ValueOf<Field>& value)
        {
            auto& component = context.Require<ComponentOf<Field>>(entity);
            if constexpr (std::is_null_pointer_v<decltype(Clean)>)
                component.*Field = value;
            else
                component.*Field = Clean(value);

            Changed(context, entity);
        }

        template<auto Field>
        MeshHandle GetMesh(const ScriptCallContext& context, const EntityRef entity)
        {
            return MeshHandle{ context.Require<ComponentOf<Field>>(entity).*Field };
        }

        template<auto Field>
        void SetMesh(const ScriptCallContext& context, const EntityRef entity, const MeshHandle& mesh)
        {
            auto& component = context.Require<ComponentOf<Field>>(entity);

            AssetMetadata metadata;
            if (mesh.Handle.IsSet() &&
                (!AssetRegistry::TryGetMetadata(mesh.Handle, metadata) || metadata.Type != AssetType::Mesh))
                throw ScriptError("A collider mesh must be an existing Mesh");

            component.*Field = mesh.Handle;
            Changed(context, entity);
        }
    }

    void RegisterColliderAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&HasCollider<Box2D>>("BoxCollider2D.Exists", "Has Box Collider 2D", Pure, { "Entity" });
        api.Register<&GetField<&Box2D::Offset>>("BoxCollider2D.GetOffset", "Get Box Collider 2D Offset", Pure, { "Entity" });
        api.Register<&SetField<&Box2D::Offset, &CheckOffset2D>>("BoxCollider2D.SetOffset", "Set Box Collider 2D Offset", Impure, { "Entity", "Offset" });
        api.Register<&GetField<&Box2D::Size>>("BoxCollider2D.GetSize", "Get Box Collider 2D Size", Pure, { "Entity" });
        api.Register<&SetField<&Box2D::Size, &ClampSize2D>>("BoxCollider2D.SetSize", "Set Box Collider 2D Size", Impure, { "Entity", "Size" });
        api.Register<&GetField<&Box2D::Density>>("BoxCollider2D.GetDensity", "Get Box Collider 2D Density", Pure, { "Entity" });
        api.Register<&SetField<&Box2D::Density, &ClampDensity>>("BoxCollider2D.SetDensity", "Set Box Collider 2D Density", Impure, { "Entity", "Density" });
        api.Register<&GetField<&Box2D::IsSensor>>("BoxCollider2D.GetIsSensor", "Get Box Collider 2D Is Sensor", Pure, { "Entity" });
        api.Register<&SetField<&Box2D::IsSensor>>("BoxCollider2D.SetIsSensor", "Set Box Collider 2D Is Sensor", Impure, { "Entity", "Is Sensor" });

        api.Register<&HasCollider<Circle2D>>("CircleCollider2D.Exists", "Has Circle Collider 2D", Pure, { "Entity" });
        api.Register<&GetField<&Circle2D::Offset>>("CircleCollider2D.GetOffset", "Get Circle Collider 2D Offset", Pure, { "Entity" });
        api.Register<&SetField<&Circle2D::Offset, &CheckOffset2D>>("CircleCollider2D.SetOffset", "Set Circle Collider 2D Offset", Impure, { "Entity", "Offset" });
        api.Register<&GetField<&Circle2D::Radius>>("CircleCollider2D.GetRadius", "Get Circle Collider 2D Radius", Pure, { "Entity" });
        api.Register<&SetField<&Circle2D::Radius, &ClampExtent>>("CircleCollider2D.SetRadius", "Set Circle Collider 2D Radius", Impure, { "Entity", "Radius" });
        api.Register<&GetField<&Circle2D::Density>>("CircleCollider2D.GetDensity", "Get Circle Collider 2D Density", Pure, { "Entity" });
        api.Register<&SetField<&Circle2D::Density, &ClampDensity>>("CircleCollider2D.SetDensity", "Set Circle Collider 2D Density", Impure, { "Entity", "Density" });
        api.Register<&GetField<&Circle2D::IsSensor>>("CircleCollider2D.GetIsSensor", "Get Circle Collider 2D Is Sensor", Pure, { "Entity" });
        api.Register<&SetField<&Circle2D::IsSensor>>("CircleCollider2D.SetIsSensor", "Set Circle Collider 2D Is Sensor", Impure, { "Entity", "Is Sensor" });

        api.Register<&HasCollider<Box3D>>("BoxCollider3D.Exists", "Has Box Collider 3D", Pure, { "Entity" });
        api.Register<&GetField<&Box3D::Center>>("BoxCollider3D.GetCenter", "Get Box Collider 3D Center", Pure, { "Entity" });
        api.Register<&SetField<&Box3D::Center, &CheckOffset3D>>("BoxCollider3D.SetCenter", "Set Box Collider 3D Center", Impure, { "Entity", "Center" });
        api.Register<&GetField<&Box3D::Size>>("BoxCollider3D.GetSize", "Get Box Collider 3D Size", Pure, { "Entity" });
        api.Register<&SetField<&Box3D::Size, &ClampSize3D>>("BoxCollider3D.SetSize", "Set Box Collider 3D Size", Impure, { "Entity", "Size" });
        api.Register<&GetField<&Box3D::IsSensor>>("BoxCollider3D.GetIsSensor", "Get Box Collider 3D Is Sensor", Pure, { "Entity" });
        api.Register<&SetField<&Box3D::IsSensor>>("BoxCollider3D.SetIsSensor", "Set Box Collider 3D Is Sensor", Impure, { "Entity", "Is Sensor" });

        api.Register<&HasCollider<Sphere3D>>("SphereCollider3D.Exists", "Has Sphere Collider 3D", Pure, { "Entity" });
        api.Register<&GetField<&Sphere3D::Center>>("SphereCollider3D.GetCenter", "Get Sphere Collider 3D Center", Pure, { "Entity" });
        api.Register<&SetField<&Sphere3D::Center, &CheckOffset3D>>("SphereCollider3D.SetCenter", "Set Sphere Collider 3D Center", Impure, { "Entity", "Center" });
        api.Register<&GetField<&Sphere3D::Radius>>("SphereCollider3D.GetRadius", "Get Sphere Collider 3D Radius", Pure, { "Entity" });
        api.Register<&SetField<&Sphere3D::Radius, &ClampExtent>>("SphereCollider3D.SetRadius", "Set Sphere Collider 3D Radius", Impure, { "Entity", "Radius" });
        api.Register<&GetField<&Sphere3D::IsSensor>>("SphereCollider3D.GetIsSensor", "Get Sphere Collider 3D Is Sensor", Pure, { "Entity" });
        api.Register<&SetField<&Sphere3D::IsSensor>>("SphereCollider3D.SetIsSensor", "Set Sphere Collider 3D Is Sensor", Impure, { "Entity", "Is Sensor" });

        api.Register<&HasCollider<Capsule3D>>("CapsuleCollider3D.Exists", "Has Capsule Collider 3D", Pure, { "Entity" });
        api.Register<&GetField<&Capsule3D::Center>>("CapsuleCollider3D.GetCenter", "Get Capsule Collider 3D Center", Pure, { "Entity" });
        api.Register<&SetField<&Capsule3D::Center, &CheckOffset3D>>("CapsuleCollider3D.SetCenter", "Set Capsule Collider 3D Center", Impure, { "Entity", "Center" });
        api.Register<&GetField<&Capsule3D::Radius>>("CapsuleCollider3D.GetRadius", "Get Capsule Collider 3D Radius", Pure, { "Entity" });
        api.Register<&SetField<&Capsule3D::Radius, &ClampExtent>>("CapsuleCollider3D.SetRadius", "Set Capsule Collider 3D Radius", Impure, { "Entity", "Radius" });
        api.Register<&GetField<&Capsule3D::Height>>("CapsuleCollider3D.GetHeight", "Get Capsule Collider 3D Height", Pure, { "Entity" });
        api.Register<&SetField<&Capsule3D::Height, &ClampExtent>>("CapsuleCollider3D.SetHeight", "Set Capsule Collider 3D Height", Impure, { "Entity", "Height" });
        api.Register<&GetField<&Capsule3D::Axis>>("CapsuleCollider3D.GetAxis", "Get Capsule Collider 3D Axis", Pure, { "Entity" });
        api.Register<&SetField<&Capsule3D::Axis>>("CapsuleCollider3D.SetAxis", "Set Capsule Collider 3D Axis", Impure, { "Entity", "Axis" });
        api.Register<&GetField<&Capsule3D::IsSensor>>("CapsuleCollider3D.GetIsSensor", "Get Capsule Collider 3D Is Sensor", Pure, { "Entity" });
        api.Register<&SetField<&Capsule3D::IsSensor>>("CapsuleCollider3D.SetIsSensor", "Set Capsule Collider 3D Is Sensor", Impure, { "Entity", "Is Sensor" });

        api.Register<&HasCollider<Hull3D>>("ConvexHullCollider3D.Exists", "Has Convex Hull Collider 3D", Pure, { "Entity" });
        api.Register<&GetMesh<&Hull3D::Mesh>>("ConvexHullCollider3D.GetMesh", "Get Convex Hull Collider 3D Mesh", Pure, { "Entity" });
        api.Register<&SetMesh<&Hull3D::Mesh>>("ConvexHullCollider3D.SetMesh", "Set Convex Hull Collider 3D Mesh", Impure, { "Entity", "Mesh" });
        api.Register<&GetField<&Hull3D::IsSensor>>("ConvexHullCollider3D.GetIsSensor", "Get Convex Hull Collider 3D Is Sensor", Pure, { "Entity" });
        api.Register<&SetField<&Hull3D::IsSensor>>("ConvexHullCollider3D.SetIsSensor", "Set Convex Hull Collider 3D Is Sensor", Impure, { "Entity", "Is Sensor" });

        api.Register<&HasCollider<Mesh3D>>("MeshCollider3D.Exists", "Has Mesh Collider 3D", Pure, { "Entity" });
        api.Register<&GetMesh<&Mesh3D::Mesh>>("MeshCollider3D.GetMesh", "Get Mesh Collider 3D Mesh", Pure, { "Entity" });
        api.Register<&SetMesh<&Mesh3D::Mesh>>("MeshCollider3D.SetMesh", "Set Mesh Collider 3D Mesh", Impure, { "Entity", "Mesh" });
        api.Register<&GetField<&Mesh3D::IsSensor>>("MeshCollider3D.GetIsSensor", "Get Mesh Collider 3D Is Sensor", Pure, { "Entity" });
        api.Register<&SetField<&Mesh3D::IsSensor>>("MeshCollider3D.SetIsSensor", "Set Mesh Collider 3D Is Sensor", Impure, { "Entity", "Is Sensor" });
    }
}
