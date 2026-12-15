#include "Engine/Assets/PhysicsMaterial2D.h"
#include "Engine/Assets/PhysicsMaterial3D.h"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace ByteForge
{
    namespace
    {
        PhysicsCombine ReadCombine(const nlohmann::json& json, const char* key)
        {
            return magic_enum::enum_cast<PhysicsCombine>(json.value(key, std::string("Average")))
                       .value_or(PhysicsCombine::Average);
        }
    }

    Result<PhysicsMaterial2D> ParsePhysicsMaterial2D(const nlohmann::json& json)
    {
        if (!json.is_object())
            return Unexpected("expected a JSON object");

        try
        {
            PhysicsMaterial2D material;
            material.Friction = json.value("friction", material.Friction);
            material.Bounciness = json.value("bounciness", material.Bounciness);
            return material;
        } catch (const nlohmann::json::exception& e)
        {
            return Unexpected(e.what());
        }
    }

    nlohmann::json SerializePhysicsMaterial2D(const PhysicsMaterial2D& material)
    {
        return nlohmann::json{
            { "friction",   material.Friction   },
            { "bounciness", material.Bounciness }
        };
    }

    Result<PhysicsMaterial3D> ParsePhysicsMaterial3D(const nlohmann::json& json)
    {
        if (!json.is_object())
            return Unexpected("expected a JSON object");

        try
        {
            PhysicsMaterial3D material;
            const f32 friction = json.value("friction", material.Friction);
            const f32 bounciness = json.value("bounciness", material.Bounciness);
            material.Friction = std::isfinite(friction) ? std::max(friction, 0.0f) : material.Friction;
            material.Bounciness = std::isfinite(bounciness) ? std::clamp(bounciness, 0.0f, 1.0f) : material.Bounciness;
            material.FrictionCombine = ReadCombine(json, "frictionCombine");
            material.BounceCombine = ReadCombine(json, "bounceCombine");
            return material;
        } catch (const nlohmann::json::exception& e)
        {
            return Unexpected(e.what());
        }
    }

    nlohmann::json SerializePhysicsMaterial3D(const PhysicsMaterial3D& material)
    {
        return nlohmann::json{
            { "friction",        material.Friction                                            },
            { "bounciness",      material.Bounciness                                          },
            { "frictionCombine", std::string(magic_enum::enum_name(material.FrictionCombine)) },
            { "bounceCombine",   std::string(magic_enum::enum_name(material.BounceCombine))   }
        };
    }
}
