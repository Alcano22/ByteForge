#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/PhysicsMaterial3D.h"
#include "Engine/Scene/PhysicsLayers.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    class Physics3DWorld;

    struct BYTEFORGE_API Rigidbody3DComponent
    {
        enum class BodyType : u8 { Static, Kinematic, Dynamic };

        static constexpr f32 MinMass = 0.001f;

        BodyType Type = BodyType::Static;

        f32 Mass = 1.0f;
        f32 LinearDamping = 0.05f;
        f32 AngularDamping = 0.05f;
        f32 GravityScale = 1.0f;
        bool ContinuousCollision = false;

        glm::bvec3 LockPosition{ false };
        glm::bvec3 LockRotation{ false };

        u32 Layer = PhysicsLayers::DefaultLayer;
        u32 CollisionMask = PhysicsLayers::AllLayers;

        Ref<PhysicsMaterial3DAsset> Material;

        Rigidbody3DComponent() = default;

        Rigidbody3DComponent(const Rigidbody3DComponent& other)
            : Type(other.Type), Mass(other.Mass), LinearDamping(other.LinearDamping),
              AngularDamping(other.AngularDamping), GravityScale(other.GravityScale),
              ContinuousCollision(other.ContinuousCollision), LockPosition(other.LockPosition),
              LockRotation(other.LockRotation), Layer(other.Layer), CollisionMask(other.CollisionMask),
              Material(other.Material) {}

        Rigidbody3DComponent& operator=(const Rigidbody3DComponent& other)
        {
            Type = other.Type;
            Mass = other.Mass;
            LinearDamping = other.LinearDamping;
            AngularDamping = other.AngularDamping;
            GravityScale = other.GravityScale;
            ContinuousCollision = other.ContinuousCollision;
            LockPosition = other.LockPosition;
            LockRotation = other.LockRotation;
            Layer = other.Layer;
            CollisionMask = other.CollisionMask;
            Material = other.Material;
            return *this;
        }

        Rigidbody3DComponent(Rigidbody3DComponent&&) noexcept = default;
        Rigidbody3DComponent& operator=(Rigidbody3DComponent&&) noexcept = default;

        [[nodiscard]] bool HasRuntimeBody() const { return m_RuntimeBodyId != InvalidBodyId; }

        void Teleport(const glm::vec3& position, const glm::quat& rotation) const;

        [[nodiscard]] glm::vec3 GetLinearVelocity() const;
        void SetLinearVelocity(const glm::vec3& velocity) const;
        [[nodiscard]] glm::vec3 GetAngularVelocity() const;
        void SetAngularVelocity(const glm::vec3& velocity) const;

        void ApplyForce(const glm::vec3& force) const;
        void ApplyForceAtPosition(const glm::vec3& force, const glm::vec3& position) const;
        void ApplyImpulse(const glm::vec3& impulse) const;
        void ApplyTorque(const glm::vec3& torque) const;

        static void Write(const Rigidbody3DComponent& component, nlohmann::json& json);
        static void Read(Rigidbody3DComponent& component, const nlohmann::json& json);

    private:
        void RequireRuntimeBody(const char* method) const;

    private:
        friend class Physics3DWorld;

        static constexpr u32 InvalidBodyId = 0xFFFFFFFFu;

        Physics3DWorld* m_RuntimeWorld = nullptr;
        u32 m_RuntimeBodyId = InvalidBodyId;
        u32 m_RuntimeSensorId = InvalidBodyId;
        glm::vec3 m_RuntimeScale{ 1.0f };
        bool m_RuntimeFailed = false;
    };
}
