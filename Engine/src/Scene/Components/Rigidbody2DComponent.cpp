#include "Engine/Scene/Components/Rigidbody2DComponent.h"
#include "Scene/Components/ComponentJson.h"

#include <box2d/box2d.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace ByteForge
{
    namespace
    {
        const char* ToString(const Rigidbody2DComponent::BodyType type)
        {
            switch (type)
            {
                case Rigidbody2DComponent::BodyType::Static:    return "Static";
                case Rigidbody2DComponent::BodyType::Kinematic: return "Kinematic";
                case Rigidbody2DComponent::BodyType::Dynamic:   return "Dynamic";
            }
            return "Static";
        }

        Rigidbody2DComponent::BodyType ToBodyType(const std::string& value)
        {
            if (value == "Kinematic") return Rigidbody2DComponent::BodyType::Kinematic;
            if (value == "Dynamic")   return Rigidbody2DComponent::BodyType::Dynamic;
            return Rigidbody2DComponent::BodyType::Static;
        }

        void WakeBodiesIn(const b2WorldId world, const b2AABB& bounds)
        {
            constexpr f32 WakeMargin = 0.05f;
            const b2AABB area{ { bounds.lowerBound.x - WakeMargin, bounds.lowerBound.y - WakeMargin },
                               { bounds.upperBound.x + WakeMargin, bounds.upperBound.y + WakeMargin } };

            std::vector<b2BodyId> bodies;
            b2World_OverlapAABB(world, area, b2DefaultQueryFilter(), [](const b2ShapeId shape, void* context)
            {
                static_cast<std::vector<b2BodyId>*>(context)->push_back(b2Shape_GetBody(shape));
                return true;
            }, &bodies);

            for (const b2BodyId body : bodies)
                b2Body_SetAwake(body, true);
        }
    }

    void Rigidbody2DComponent::RequireRuntimeBody(const char* method) const
    {
        if (m_RuntimeBodyId != 0) return;

        throw LogicError("Rigidbody2DComponent::{}: the physics body does not exist yet "
                         "(it is created the first time the entity's Scene runs OnUpdate)", method);
    }

    glm::vec2 Rigidbody2DComponent::GetLinearVelocity() const
    {
        RequireRuntimeBody("GetLinearVelocity");

        const b2Vec2 velocity = b2Body_GetLinearVelocity(b2LoadBodyId(m_RuntimeBodyId));
        return { velocity.x, velocity.y };
    }

    void Rigidbody2DComponent::SetLinearVelocity(const glm::vec2& velocity) const
    {
        RequireRuntimeBody("SetLinearVelocity");

        b2Body_SetLinearVelocity(b2LoadBodyId(m_RuntimeBodyId), { velocity.x, velocity.y });
    }

    void Rigidbody2DComponent::ApplyForceToCenter(const glm::vec2& force, const bool wake) const
    {
        RequireRuntimeBody("ApplyForceToCenter");

        b2Body_ApplyForceToCenter(b2LoadBodyId(m_RuntimeBodyId), { force.x, force.y }, wake);
    }

    void Rigidbody2DComponent::ApplyLinearImpulseToCenter(const glm::vec2& impulse, const bool wake) const
    {
        RequireRuntimeBody("ApplyLinearImpulseToCenter");

        b2Body_ApplyLinearImpulseToCenter(b2LoadBodyId(m_RuntimeBodyId), { impulse.x, impulse.y }, wake);
    }

    void Rigidbody2DComponent::Teleport(const glm::vec2& position, const f32 rotation) const
    {
        if (m_RuntimeBodyId == 0) return;

        constexpr f32 Tolerance = 1e-5f;
        const b2BodyId body = b2LoadBodyId(m_RuntimeBodyId);
        const b2Vec2 oldPosition = b2Body_GetPosition(body);
        const f32 oldRotation = b2Rot_GetAngle(b2Body_GetRotation(body));
        const b2AABB oldBounds = b2Body_ComputeAABB(body);

        b2Body_SetTransform(body, { position.x, position.y }, b2MakeRot(rotation));

        const bool moved = glm::distance(position, { oldPosition.x, oldPosition.y }) > Tolerance ||
                           std::abs(rotation - oldRotation) > Tolerance;
        if (!moved || !b2Body_IsEnabled(body)) return;

        b2Body_SetAwake(body, true);
        WakeBodiesIn(b2Body_GetWorld(body), oldBounds);
    }

    void Rigidbody2DComponent::Write(const Rigidbody2DComponent& component, nlohmann::json& json)
    {
        json["type"]          = ToString(component.Type);
        json["fixedRotation"] = component.FixedRotation;
        json["gravityScale"]  = component.GravityScale;
        json["layer"]         = component.Layer;
        json["collisionMask"] = component.CollisionMask;
        ComponentJson::WritePhysicsMaterial2D(json, component.Material);
    }

    void Rigidbody2DComponent::Read(Rigidbody2DComponent& component, const nlohmann::json& json)
    {
        component.Type          = ToBodyType(json.value("type", std::string("Static")));
        component.FixedRotation = json.value("fixedRotation", false);
        component.GravityScale  = json.value("gravityScale", 1.0f);
        component.Layer         = std::min<u32>(json.value("layer", PhysicsLayers::DefaultLayer),
                                                PhysicsLayers::Count - 1);
        component.CollisionMask = json.value("collisionMask", PhysicsLayers::AllLayers);
        component.Material      = ComponentJson::ReadPhysicsMaterial2D(json);
    }
}
