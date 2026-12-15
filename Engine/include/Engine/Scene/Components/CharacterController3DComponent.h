#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Scene/PhysicsLayers.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include <vector>

namespace ByteForge
{
    class Physics3DWorld;
    class SceneRuntime;

    namespace CollisionFlags3D
    {
        inline constexpr u8 None  = 0;
        inline constexpr u8 Sides = 1 << 0;
        inline constexpr u8 Above = 1 << 1;
        inline constexpr u8 Below = 1 << 2;
    }

    struct ControllerHit3D
    {
        UUID Collider{ 0 };
        UUID Body{ 0 };
        glm::vec3 Point{ 0.0f };
        glm::vec3 Normal{ 0.0f };
        glm::vec3 MoveDirection{ 0.0f };
    };

    struct BYTEFORGE_API CharacterController3DComponent
    {
        static constexpr f32 MinMass = 0.001f;

        f32 Radius = 0.5f;
        f32 Height = 2.0f;
        glm::vec3 Center{ 0.0f };
        f32 SlopeLimit = 45.0f;
        f32 StepOffset = 0.3f;
        f32 SkinWidth = 0.02f;
        f32 Mass = 70.0f;
        f32 PushStrength = 100.0f;

        u32 Layer = PhysicsLayers::DefaultLayer;
        u32 CollisionMask = PhysicsLayers::AllLayers;

        CharacterController3DComponent() = default;

        CharacterController3DComponent(const CharacterController3DComponent& other)
            : Radius(other.Radius), Height(other.Height), Center(other.Center), SlopeLimit(other.SlopeLimit),
              StepOffset(other.StepOffset), SkinWidth(other.SkinWidth), Mass(other.Mass),
              PushStrength(other.PushStrength), Layer(other.Layer), CollisionMask(other.CollisionMask) {}

        CharacterController3DComponent& operator=(const CharacterController3DComponent& other)
        {
            Radius = other.Radius;
            Height = other.Height;
            Center = other.Center;
            SlopeLimit = other.SlopeLimit;
            StepOffset = other.StepOffset;
            SkinWidth = other.SkinWidth;
            Mass = other.Mass;
            PushStrength = other.PushStrength;
            Layer = other.Layer;
            CollisionMask = other.CollisionMask;
            return *this;
        }

        CharacterController3DComponent(CharacterController3DComponent&&) noexcept = default;
        CharacterController3DComponent& operator=(CharacterController3DComponent&&) noexcept = default;

        [[nodiscard]] bool HasRuntimeCharacter() const { return m_RuntimeWorld != nullptr; }

        [[nodiscard]] bool IsGrounded() const { return m_Grounded; }
        [[nodiscard]] glm::vec3 GetGroundNormal() const { return m_GroundNormal; }
        [[nodiscard]] glm::vec3 GetVelocity() const { return m_Velocity; }
        [[nodiscard]] u8 GetCollisionFlags() const { return m_CollisionFlags; }

        [[nodiscard]] const ControllerHit3D& GetCurrentHit() const { return m_CurrentHit; }

        static void Write(const CharacterController3DComponent& component, nlohmann::json& json);
        static void Read(CharacterController3DComponent& component, const nlohmann::json& json);

    private:
        friend class Physics3DWorld;
        friend class SceneRuntime;

        Physics3DWorld* m_RuntimeWorld = nullptr;
        bool m_RuntimeFailed = false;

        bool m_Grounded = false;
        glm::vec3 m_GroundNormal{ 0.0f, 1.0f, 0.0f };
        glm::vec3 m_Velocity{ 0.0f };
        u8 m_CollisionFlags = CollisionFlags3D::None;

        std::vector<ControllerHit3D> m_PendingHits;
        ControllerHit3D m_CurrentHit;
    };
}
