#include "Scripting/API/LightAPI.h"

#include "Engine/Renderer/Light3D.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scripting/API/ScriptAPI.h"

#include <algorithm>
#include <type_traits>

namespace ByteForge
{
    namespace
    {
        template<typename Light>
        constexpr f32 MaxOuterAngle = std::is_same_v<Light, Light2DComponent> ? Light2DComponent::MaxAngle
                                                                              : Light3D::MaxSpotAngle;

        // The argument order also turns NaN into 0.
        f32 NotNegative(const f32 value) { return std::max(0.0f, value); }

        template<typename Light>
        bool LightExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<Light>();
        }

        template<typename Light>
        glm::vec3 LightGetColor(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Light>(entity).Color;
        }

        template<typename Light>
        void LightSetColor(const ScriptCallContext& context, const EntityRef entity, const glm::vec3& color)
        {
            context.Require<Light>(entity).Color = glm::max(glm::vec3(0.0f), color);
        }

        template<typename Light>
        f32 LightGetIntensity(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Light>(entity).Intensity;
        }

        template<typename Light>
        void LightSetIntensity(const ScriptCallContext& context, const EntityRef entity, const f32 intensity)
        {
            context.Require<Light>(entity).Intensity = NotNegative(intensity);
        }

        template<typename Light>
        f32 LightGetInnerAngle(const ScriptCallContext& context, const EntityRef entity)
        {
            return glm::degrees(context.Require<Light>(entity).InnerAngle);
        }

        template<typename Light>
        void LightSetInnerAngle(const ScriptCallContext& context, const EntityRef entity, const f32 degrees)
        {
            auto& light = context.Require<Light>(entity);
            light.InnerAngle = std::min(NotNegative(glm::radians(degrees)), light.OuterAngle);
        }

        template<typename Light>
        f32 LightGetOuterAngle(const ScriptCallContext& context, const EntityRef entity)
        {
            return glm::degrees(context.Require<Light>(entity).OuterAngle);
        }

        template<typename Light>
        void LightSetOuterAngle(const ScriptCallContext& context, const EntityRef entity, const f32 degrees)
        {
            auto& light = context.Require<Light>(entity);
            light.OuterAngle = std::min(NotNegative(glm::radians(degrees)), MaxOuterAngle<Light>);
            light.InnerAngle = std::min(light.InnerAngle, light.OuterAngle);
        }

        f32 Light2DGetRadius(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Light2DComponent>(entity).Radius;
        }

        void Light2DSetRadius(const ScriptCallContext& context, const EntityRef entity, const f32 radius)
        {
            auto& light = context.Require<Light2DComponent>(entity);
            light.Radius = NotNegative(radius);
            light.InnerRadius = std::min(light.InnerRadius, light.Radius);
        }

        f32 Light2DGetInnerRadius(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Light2DComponent>(entity).InnerRadius;
        }

        void Light2DSetInnerRadius(const ScriptCallContext& context, const EntityRef entity, const f32 radius)
        {
            auto& light = context.Require<Light2DComponent>(entity);
            light.InnerRadius = std::min(NotNegative(radius), light.Radius);
        }

        f32 Light3DGetRange(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Light3DComponent>(entity).Range;
        }

        void Light3DSetRange(const ScriptCallContext& context, const EntityRef entity, const f32 range)
        {
            context.Require<Light3DComponent>(entity).Range = NotNegative(range);
        }

        bool Light3DGetCastShadows(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Light3DComponent>(entity).CastShadows;
        }

        void Light3DSetCastShadows(const ScriptCallContext& context, const EntityRef entity, const bool castShadows)
        {
            context.Require<Light3DComponent>(entity).CastShadows = castShadows;
        }
    }

    void RegisterLightAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&LightExists<Light2DComponent>>("Light2D.Exists", "Has Light 2D", Pure, { "Entity" });
        api.Register<&LightGetColor<Light2DComponent>>("Light2D.GetColor", "Get Light Color 2D", Pure, { "Entity" });
        api.Register<&LightSetColor<Light2DComponent>>("Light2D.SetColor", "Set Light Color 2D", Impure, { "Entity", "Color" });
        api.Register<&LightGetIntensity<Light2DComponent>>("Light2D.GetIntensity", "Get Light Intensity 2D", Pure, { "Entity" });
        api.Register<&LightSetIntensity<Light2DComponent>>("Light2D.SetIntensity", "Set Light Intensity 2D", Impure, { "Entity", "Intensity" });
        api.Register<&Light2DGetRadius>("Light2D.GetRadius", "Get Light Radius", Pure, { "Entity" });
        api.Register<&Light2DSetRadius>("Light2D.SetRadius", "Set Light Radius", Impure, { "Entity", "Radius" });
        api.Register<&Light2DGetInnerRadius>("Light2D.GetInnerRadius", "Get Light Inner Radius", Pure, { "Entity" });
        api.Register<&Light2DSetInnerRadius>("Light2D.SetInnerRadius", "Set Light Inner Radius", Impure, { "Entity", "Radius" });
        api.Register<&LightGetInnerAngle<Light2DComponent>>("Light2D.GetInnerAngle", "Get Light Inner Angle 2D", Pure, { "Entity" });
        api.Register<&LightSetInnerAngle<Light2DComponent>>("Light2D.SetInnerAngle", "Set Light Inner Angle 2D", Impure, { "Entity", "Degrees" });
        api.Register<&LightGetOuterAngle<Light2DComponent>>("Light2D.GetOuterAngle", "Get Light Outer Angle 2D", Pure, { "Entity" });
        api.Register<&LightSetOuterAngle<Light2DComponent>>("Light2D.SetOuterAngle", "Set Light Outer Angle 2D", Impure, { "Entity", "Degrees" });

        api.Register<&LightExists<Light3DComponent>>("Light3D.Exists", "Has Light 3D", Pure, { "Entity" });
        api.Register<&LightGetColor<Light3DComponent>>("Light3D.GetColor", "Get Light Color 3D", Pure, { "Entity" });
        api.Register<&LightSetColor<Light3DComponent>>("Light3D.SetColor", "Set Light Color 3D", Impure, { "Entity", "Color" });
        api.Register<&LightGetIntensity<Light3DComponent>>("Light3D.GetIntensity", "Get Light Intensity 3D", Pure, { "Entity" });
        api.Register<&LightSetIntensity<Light3DComponent>>("Light3D.SetIntensity", "Set Light Intensity 3D", Impure, { "Entity", "Intensity" });
        api.Register<&Light3DGetRange>("Light3D.GetRange", "Get Light Range", Pure, { "Entity" });
        api.Register<&Light3DSetRange>("Light3D.SetRange", "Set Light Range", Impure, { "Entity", "Range" });
        api.Register<&Light3DGetCastShadows>("Light3D.GetCastShadows", "Get Cast Shadows", Pure, { "Entity" });
        api.Register<&Light3DSetCastShadows>("Light3D.SetCastShadows", "Set Cast Shadows", Impure, { "Entity", "Cast Shadows" });
        api.Register<&LightGetInnerAngle<Light3DComponent>>("Light3D.GetInnerAngle", "Get Light Inner Angle 3D", Pure, { "Entity" });
        api.Register<&LightSetInnerAngle<Light3DComponent>>("Light3D.SetInnerAngle", "Set Light Inner Angle 3D", Impure, { "Entity", "Degrees" });
        api.Register<&LightGetOuterAngle<Light3DComponent>>("Light3D.GetOuterAngle", "Get Light Outer Angle 3D", Pure, { "Entity" });
        api.Register<&LightSetOuterAngle<Light3DComponent>>("Light3D.SetOuterAngle", "Set Light Outer Angle 3D", Impure, { "Entity", "Degrees" });
    }
}
