#include "Engine/Scene/Components/Rigidbody3DComponent.h"
#include "Engine/Scene/Physics3DWorld.h"
#include "Scene/Components/ComponentJson.h"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace ByteForge
{
    namespace
    {
        nlohmann::json WriteAxes(const glm::bvec3& axes)
        {
            return nlohmann::json::array({ axes.x, axes.y, axes.z });
        }

        glm::bvec3 ReadAxes(const nlohmann::json& json, const char* key)
        {
            glm::bvec3 axes{ false };
            const auto it = json.find(key);
            if (it == json.end() || !it->is_array() || it->size() != 3) return axes;

            for (glm::length_t i = 0; i < 3; ++i)
            {
                const auto& value = (*it)[static_cast<usize>(i)];
                axes[i] = value.is_boolean() && value.get<bool>();
            }
            return axes;
        }

        f32 ReadFinite(const nlohmann::json& json, const char* key, const f32 fallback, const f32 min)
        {
            const f32 value = json.value(key, fallback);
            return std::isfinite(value) ? std::max(value, min) : fallback;
        }
    }

    void Rigidbody3DComponent::RequireRuntimeBody(const char* method) const
    {
        if (!HasRuntimeBody())
        {
            throw LogicError("Rigidbody3DComponent::{}: the physics body does not exist yet "
                             "(it is created the first time the entity's Scene runs OnUpdate)", method);
        }
    }

    void Rigidbody3DComponent::Teleport(const glm::vec3& position, const glm::quat& rotation) const
    {
        RequireRuntimeBody("Teleport");
        m_RuntimeWorld->Teleport(*this, position, rotation);
    }

    glm::vec3 Rigidbody3DComponent::GetLinearVelocity() const
    {
        RequireRuntimeBody("GetLinearVelocity");
        return m_RuntimeWorld->GetLinearVelocity(*this);
    }

    void Rigidbody3DComponent::SetLinearVelocity(const glm::vec3& velocity) const
    {
        RequireRuntimeBody("SetLinearVelocity");
        m_RuntimeWorld->SetLinearVelocity(*this, velocity);
    }

    glm::vec3 Rigidbody3DComponent::GetAngularVelocity() const
    {
        RequireRuntimeBody("GetAngularVelocity");
        return m_RuntimeWorld->GetAngularVelocity(*this);
    }

    void Rigidbody3DComponent::SetAngularVelocity(const glm::vec3& velocity) const
    {
        RequireRuntimeBody("SetAngularVelocity");
        m_RuntimeWorld->SetAngularVelocity(*this, velocity);
    }

    void Rigidbody3DComponent::ApplyForce(const glm::vec3& force) const
    {
        RequireRuntimeBody("ApplyForce");
        m_RuntimeWorld->AddForce(*this, force);
    }

    void Rigidbody3DComponent::ApplyForceAtPosition(const glm::vec3& force, const glm::vec3& position) const
    {
        RequireRuntimeBody("ApplyForceAtPosition");
        m_RuntimeWorld->AddForceAtPosition(*this, force, position);
    }

    void Rigidbody3DComponent::ApplyImpulse(const glm::vec3& impulse) const
    {
        RequireRuntimeBody("ApplyImpulse");
        m_RuntimeWorld->AddImpulse(*this, impulse);
    }

    void Rigidbody3DComponent::ApplyTorque(const glm::vec3& torque) const
    {
        RequireRuntimeBody("ApplyTorque");
        m_RuntimeWorld->AddTorque(*this, torque);
    }

    void Rigidbody3DComponent::Write(const Rigidbody3DComponent& component, nlohmann::json& json)
    {
        json["type"]                = std::string(magic_enum::enum_name(component.Type));
        json["mass"]                = component.Mass;
        json["linearDamping"]       = component.LinearDamping;
        json["angularDamping"]      = component.AngularDamping;
        json["gravityScale"]        = component.GravityScale;
        json["continuousCollision"] = component.ContinuousCollision;
        json["lockPosition"]        = WriteAxes(component.LockPosition);
        json["lockRotation"]        = WriteAxes(component.LockRotation);
        json["layer"]               = component.Layer;
        json["collisionMask"]       = component.CollisionMask;

        ComponentJson::WritePhysicsMaterial3D(json, component.Material);
    }

    void Rigidbody3DComponent::Read(Rigidbody3DComponent& component, const nlohmann::json& json)
    {
        const Rigidbody3DComponent defaults;

        const std::optional<BodyType> type = magic_enum::enum_cast<BodyType>(json.value("type", std::string("Static")));
        component.Type = type.value_or(BodyType::Static);

        component.Mass           = ReadFinite(json, "mass", defaults.Mass, MinMass);
        component.LinearDamping  = ReadFinite(json, "linearDamping", defaults.LinearDamping, 0.0f);
        component.AngularDamping = ReadFinite(json, "angularDamping", defaults.AngularDamping, 0.0f);

        const f32 gravity = json.value("gravityScale", defaults.GravityScale);
        component.GravityScale = std::isfinite(gravity) ? gravity : defaults.GravityScale;

        component.ContinuousCollision = json.value("continuousCollision", false);
        component.LockPosition = ReadAxes(json, "lockPosition");
        component.LockRotation = ReadAxes(json, "lockRotation");
        component.Layer = std::min(json.value("layer", PhysicsLayers::DefaultLayer), PhysicsLayers::Count - 1);
        component.CollisionMask = json.value("collisionMask", PhysicsLayers::AllLayers);

        component.Material = ComponentJson::ReadPhysicsMaterial3D(json);
    }
}
