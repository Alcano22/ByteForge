#include "Scripting/API/CameraAPI.h"
#include "Engine/Scripting/API/ScriptAPI.h"
#include "Engine/Input/Input.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneCamera.h"

#include <algorithm>

namespace ByteForge
{
    namespace
    {
        constexpr f32 MinOrthographicSize = 0.01f;

        glm::vec2 GetViewport() { return glm::max(Input::GetViewportSize(), glm::vec2(1.0f)); }

        SceneCamera ResolveCamera(const ScriptCallContext& context, const EntityRef entity)
        {
            const auto& settings = context.Require<CameraComponent>(entity);
            const glm::vec2 viewport = GetViewport();
            return MakeSceneCamera(settings, context.Resolve(entity).GetRenderTransform(), viewport.x / viewport.y);
        }

        bool CameraExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<CameraComponent>();
        }

        EntityRef CameraGetPrimary(const ScriptCallContext& context)
        {
            const Entity camera = context.RequireScene().GetPrimaryCamera();
            return camera.IsValid() ? EntityRef{ camera.GetUUID() } : EntityRef{};
        }

        void CameraMakePrimary(const ScriptCallContext& context, const EntityRef entity)
        {
            static_cast<void>(context.Require<CameraComponent>(entity));

            const Entity target = context.Resolve(entity);
            context.RequireScene().Each<CameraComponent>([&target](const Entity other, CameraComponent& camera)
            {
                camera.Primary = other == target;
            });
        }

        f32 CameraGetSize(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<CameraComponent>(entity).OrthographicSize;
        }

        void CameraSetSize(const ScriptCallContext& context, const EntityRef entity, const f32 size)
        {
            context.Require<CameraComponent>(entity).OrthographicSize = std::max(MinOrthographicSize, size);
        }

        f32 CameraGetFieldOfView(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<CameraComponent>(entity).FieldOfView;
        }

        void CameraSetFieldOfView(const ScriptCallContext& context, const EntityRef entity, const f32 degrees)
        {
            context.Require<CameraComponent>(entity).FieldOfView =
                std::min(std::max(SceneCamera::MinFieldOfView, degrees), SceneCamera::MaxFieldOfView);
        }

        glm::vec4 CameraGetBackgroundColor(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<CameraComponent>(entity).ClearColor;
        }

        void CameraSetBackgroundColor(const ScriptCallContext& context, const EntityRef entity, const glm::vec4& color)
        {
            context.Require<CameraComponent>(entity).ClearColor = color;
        }

        glm::vec3 CameraWorldToScreen(const ScriptCallContext& context, const EntityRef entity, const glm::vec3& world)
        {
            return WorldToViewportPoint(ResolveCamera(context, entity), world, GetViewport());
        }

        glm::vec2 CameraScreenToWorld(const ScriptCallContext& context, const EntityRef entity,
                                      const glm::vec2& point, const f32 planeZ)
        {
            return ViewportPointToWorld(ResolveCamera(context, entity), point, GetViewport(), planeZ);
        }

        glm::vec3 CameraGetRayOrigin(const ScriptCallContext& context, const EntityRef entity, const glm::vec2& point)
        {
            return ViewportPointToRay(ResolveCamera(context, entity), point, GetViewport()).Origin;
        }

        glm::vec3 CameraGetRayDirection(const ScriptCallContext& context, const EntityRef entity,
                                        const glm::vec2& point)
        {
            return ViewportPointToRay(ResolveCamera(context, entity), point, GetViewport()).Direction;
        }
    }

    void RegisterCameraAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&CameraExists>("Camera.Exists", "Has Camera", Pure, { "Entity" });
        api.Register<&CameraGetPrimary>("Camera.GetPrimary", "Get Main Camera", Pure);
        api.Register<&CameraMakePrimary>("Camera.MakePrimary", "Make Main Camera", Impure, { "Entity" });
        api.Register<&CameraGetSize>("Camera.GetSize", "Get Camera Size", Pure, { "Entity" });
        api.Register<&CameraSetSize>("Camera.SetSize", "Set Camera Size", Impure, { "Entity", "Size" });
        api.Register<&CameraGetFieldOfView>("Camera.GetFieldOfView", "Get Field of View", Pure, { "Entity" });
        api.Register<&CameraSetFieldOfView>("Camera.SetFieldOfView", "Set Field of View", Impure, { "Entity", "Degrees" });
        api.Register<&CameraGetBackgroundColor>("Camera.GetBackgroundColor", "Get Background Color", Pure, { "Entity" });
        api.Register<&CameraSetBackgroundColor>("Camera.SetBackgroundColor", "Set Background Color", Impure, { "Entity", "Color" });
        api.Register<&CameraWorldToScreen>("Camera.WorldToScreen", "World To Screen", Pure, { "Entity", "World" });
        api.Register<&CameraScreenToWorld>("Camera.ScreenToWorld", "Screen To World", Pure, { "Entity", "Point", "Plane Z" });
        api.Register<&CameraGetRayOrigin>("Camera.GetRayOrigin", "Get Ray Origin", Pure, { "Entity", "Point" });
        api.Register<&CameraGetRayDirection>("Camera.GetRayDirection", "Get Ray Direction", Pure, { "Entity", "Point" });
    }
}
