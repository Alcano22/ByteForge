#include "Scripting/API/CoreAPI.h"
#include "Scripting/API/TilemapAPI.h"
#include "Scripting/API/ScriptQuaternion.h"

#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/Prefab.h"
#include "Engine/Audio/AudioEngine.h"
#include "Engine/Core/Log.h"
#include "Engine/Input/Input.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/RaycastHit2D.h"
#include "Engine/Scene/SceneCamera.h"
#include "Engine/Scene/ScenePhysics.h"
#include "Engine/Scene/SceneRuntime.h"
#include "Engine/Scripting/API/ScriptAPI.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>

namespace ByteForge
{
    namespace Detail
    {
        inline constexpr auto Rigidbody2DTypeValues = ReflectScriptEnumValues<Rigidbody2DComponent::BodyType>();
    }

    template<>
    struct ScriptEnumOf<Rigidbody2DComponent::BodyType>
    {
        static constexpr ScriptEnum Value{ "Body Type 2D", Detail::Rigidbody2DTypeValues };
    };

    namespace
    {
        constexpr CameraComponent DefaultCamera;
        constexpr TransformComponent DefaultTransform;

        void DebugLog(const ScriptCallContext&, const std::string& message) { SCRIPT_INFO("{}", message); }

        SceneRuntime& RequireRuntime(const ScriptCallContext& context)
        {
            SceneRuntime* runtime = context.RequireScene().GetRuntime();
            if (runtime == nullptr)
                throw ScriptError("The scene is not running");

            return *runtime;
        }

        TransformComponent GetWorld(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).GetWorldTransform();
        }

        void SetWorld(const ScriptCallContext& context, const EntityRef entity, const TransformComponent& world)
        {
            context.Resolve(entity).SetWorldTransform(world);
        }

        bool EntityIsValid(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.ActiveScene != nullptr && entity.IsSet() &&
                   context.ActiveScene->FindEntityByUUID(entity.Id).IsValid();
        }

        std::string EntityGetName(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<TagComponent>(entity).Tag;
        }

        EntityRef EntityCreate(const ScriptCallContext& context, const std::string& name)
        {
            const Entity entity = context.RequireScene().CreateEntity(name);
            return EntityRef{ entity.GetUUID() };
        }

        EntityRef EntityInstantiate(const ScriptCallContext& context, const EntityRef source)
        {
            const Entity original = context.Resolve(source);
            const Entity copy = context.RequireScene().DuplicateEntity(original);
            return EntityRef{ copy.GetUUID() };
        }

        EntityRef EntityFindByName(const ScriptCallContext& context, const std::string& name)
        {
            EntityRef result;

            context.RequireScene().Each<TagComponent>([&](const Entity entity, const TagComponent& tag)
            {
                if (!result.IsSet() && tag.Tag == name)
                    result = EntityRef{ entity.GetUUID() };
            });

            return result;
        }

        void EntityDestroy(const ScriptCallContext& context, const EntityRef entity)
        {
            const Entity target = context.Resolve(entity);
            RequireRuntime(context).QueueDestroyEntity(target.GetUUID());
        }

        void EntitySetActive(const ScriptCallContext& context, const EntityRef entity, const bool active)
        {
            context.Resolve(entity).SetActive(active);
        }

        bool EntityIsActiveSelf(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).IsActiveSelf();
        }

        bool EntityIsActiveInHierarchy(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).IsActiveInHierarchy();
        }

        EntityRef EntityGetParent(const ScriptCallContext& context, const EntityRef entity)
        {
            const Entity parent = context.Resolve(entity).GetParent();
            return parent.IsValid() ? EntityRef{ parent.GetUUID() } : EntityRef{};
        }

        void EntitySetParent(const ScriptCallContext& context, const EntityRef entity, const EntityRef parent,
                             const bool keepWorldTransform)
        {
            const Entity child = context.Resolve(entity);
            const Entity newParent = parent.IsSet() ? context.Resolve(parent) : Entity{};

            if (newParent.IsValid() && (newParent == child || newParent.IsDescendantOf(child)))
                throw ScriptError("An entity cannot become a child of itself or of one of its own children");

            child.SetParent(newParent, keepWorldTransform);
        }

        i32 EntityGetChildCount(const ScriptCallContext& context, const EntityRef entity)
        {
            return static_cast<i32>(context.Resolve(entity).GetChildren().size());
        }

        EntityRef EntityGetChild(const ScriptCallContext& context, const EntityRef entity, const i32 index)
        {
            const std::vector<Entity> children = context.Resolve(entity).GetChildren();
            if (index < 0 || static_cast<usize>(index) >= children.size())
            {
                throw ScriptError("Child index {} is out of range (the entity has {} children)",
                                  index, children.size());
            }

            return EntityRef{ children[static_cast<usize>(index)].GetUUID() };
        }

        void EntityAddComponent(const ScriptCallContext& context, const EntityRef entity, const std::string& type)
        {
            const Entity target = context.Resolve(entity);
            if (!RequireRuntime(context).AddComponent(target, type))
                throw ScriptError("'{}' could not be added to '{}'", type, target.GetTag());
        }

        void EntityRemoveComponent(const ScriptCallContext& context, const EntityRef entity, const std::string& type)
        {
            const Entity target = context.Resolve(entity);
            if (!RequireRuntime(context).QueueRemoveComponent(target, type))
                throw ScriptError("'{}' cannot be removed from '{}'", type, target.GetTag());
        }

        EntityRef SpawnPrefab(const ScriptCallContext& context, const PrefabHandle prefab, const Entity parent,
                              const std::optional<glm::vec2> position)
        {
            if (!prefab.IsSet())
                throw ScriptError("Prefab.Instantiate needs a prefab");

            const auto instance = Prefab::Instantiate(context.RequireScene(), prefab.Handle, parent, position);
            if (!instance)
                throw ScriptError(instance.error());

            return EntityRef{ instance->GetUUID() };
        }

        EntityRef PrefabInstantiate(const ScriptCallContext& context, const PrefabHandle prefab)
        {
            return SpawnPrefab(context, prefab, {}, std::nullopt);
        }

        EntityRef PrefabInstantiateAt(const ScriptCallContext& context, const PrefabHandle prefab,
                                      const glm::vec2& position)
        {
            return SpawnPrefab(context, prefab, {}, position);
        }

        EntityRef PrefabInstantiateAsChild(const ScriptCallContext& context, const PrefabHandle prefab,
                                           const EntityRef parent)
        {
            return SpawnPrefab(context, prefab, context.Resolve(parent), std::nullopt);
        }

        void SceneLoad(const ScriptCallContext& context, const SceneHandle scene)
        {
            if (!scene.IsSet())
                throw ScriptError("Scene.Load needs a scene");

            RequireRuntime(context).RequestSceneLoad(scene.Handle);
        }

        void SceneLoadByName(const ScriptCallContext& context, const std::string& name)
        {
            for (const AssetMetadata& metadata : AssetRegistry::GetAssetsOfType(AssetType::Scene))
            {
                if (ToUtf8(metadata.Path.stem()) != name && ToGenericUtf8(metadata.Path) != name) continue;

                RequireRuntime(context).RequestSceneLoad(metadata.Handle);
                return;
            }

            throw ScriptError("There is no scene named '{}'", name);
        }

        void TeleportBodyToTransform(const ScriptCallContext& context, const EntityRef entity)
        {
            context.RequireScene().GetPhysics().SyncRuntimeBodies(context.Resolve(entity));
        }

        glm::vec3 TransformGetPosition(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetWorld(context, entity).Position;
        }

        void TransformSetPosition(const ScriptCallContext& context, const EntityRef entity, const glm::vec3& position)
        {
            TransformComponent world = GetWorld(context, entity);
            world.Position = position;
            SetWorld(context, entity, world);
            TeleportBodyToTransform(context, entity);
        }

        f32 TransformGetRotation(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetWorld(context, entity).GetRotation2D();
        }

        void TransformSetRotation(const ScriptCallContext& context, const EntityRef entity, const f32 rotation)
        {
            TransformComponent world = GetWorld(context, entity);
            world.SetRotation2D(rotation);
            SetWorld(context, entity, world);
            TeleportBodyToTransform(context, entity);
        }

        glm::vec2 TransformGetScale(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetWorld(context, entity).GetScale2D();
        }

        void TransformSetScale(const ScriptCallContext& context, const EntityRef entity, const glm::vec2& scale)
        {
            TransformComponent world = GetWorld(context, entity);
            world.Scale = glm::vec3(scale, world.Scale.z);
            SetWorld(context, entity, world);
        }

        glm::vec3 TransformGetLocalPosition(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<TransformComponent>(entity).Position;
        }

        void TransformSetLocalPosition(const ScriptCallContext& context, const EntityRef entity,
                                       const glm::vec3& position)
        {
            context.Require<TransformComponent>(entity).Position = position;
            TeleportBodyToTransform(context, entity);
        }

        f32 TransformGetLocalRotation(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<TransformComponent>(entity).GetRotation2D();
        }

        void TransformSetLocalRotation(const ScriptCallContext& context, const EntityRef entity, const f32 rotation)
        {
            context.Require<TransformComponent>(entity).SetRotation2D(rotation);
            TeleportBodyToTransform(context, entity);
        }

        glm::vec2 TransformGetLocalScale(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<TransformComponent>(entity).GetScale2D();
        }

        void TransformSetLocalScale(const ScriptCallContext& context, const EntityRef entity, const glm::vec2& scale)
        {
            auto& transform = context.Require<TransformComponent>(entity);
            transform.Scale = glm::vec3(scale, transform.Scale.z);
        }

        glm::vec4 TransformGetRotation3D(const ScriptCallContext& context, const EntityRef entity)
        {
            return ToScriptQuaternion(GetWorld(context, entity).Rotation);
        }

        void TransformSetRotation3D(const ScriptCallContext& context, const EntityRef entity, const glm::vec4& rotation)
        {
            TransformComponent world = GetWorld(context, entity);
            world.Rotation = FromScriptQuaternion(rotation);
            SetWorld(context, entity, world);
            TeleportBodyToTransform(context, entity);
        }

        glm::vec3 TransformGetEulerAngles(const ScriptCallContext& context, const EntityRef entity)
        {
            return glm::degrees(glm::eulerAngles(GetWorld(context, entity).Rotation));
        }

        void TransformSetEulerAngles(const ScriptCallContext& context, const EntityRef entity, const glm::vec3& degrees)
        {
            TransformComponent world = GetWorld(context, entity);
            world.Rotation = glm::quat(glm::radians(degrees));
            SetWorld(context, entity, world);
            TeleportBodyToTransform(context, entity);
        }

        glm::vec3 TransformGetScale3D(const ScriptCallContext& context, const EntityRef entity)
        {
            return GetWorld(context, entity).Scale;
        }

        void TransformSetScale3D(const ScriptCallContext& context, const EntityRef entity, const glm::vec3& scale)
        {
            TransformComponent world = GetWorld(context, entity);
            world.Scale = scale;
            SetWorld(context, entity, world);
        }

        glm::vec4 TransformGetLocalRotation3D(const ScriptCallContext& context, const EntityRef entity)
        {
            return ToScriptQuaternion(context.Require<TransformComponent>(entity).Rotation);
        }

        void TransformSetLocalRotation3D(const ScriptCallContext& context, const EntityRef entity,
                                         const glm::vec4& rotation)
        {
            context.Require<TransformComponent>(entity).Rotation = FromScriptQuaternion(rotation);
            TeleportBodyToTransform(context, entity);
        }

        glm::vec3 TransformGetLocalScale3D(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<TransformComponent>(entity).Scale;
        }

        void TransformSetLocalScale3D(const ScriptCallContext& context, const EntityRef entity, const glm::vec3& scale)
        {
            context.Require<TransformComponent>(entity).Scale = scale;
        }

        glm::vec3 TransformGetForward(const ScriptCallContext& context, const EntityRef entity)
        {
            return glm::normalize(GetWorld(context, entity).Rotation) * glm::vec3(0.0f, 0.0f, -1.0f);
        }

        glm::vec3 TransformGetRenderPosition(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).GetRenderTransform().Position;
        }

        glm::vec4 TransformGetRenderRotation(const ScriptCallContext& context, const EntityRef entity)
        {
            return ToScriptQuaternion(context.Resolve(entity).GetRenderTransform().Rotation);
        }

        bool SpriteRendererExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<SpriteRendererComponent>();
        }

        i32 SpriteRendererGetSortingLayer(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<SpriteRendererComponent>(entity).SortingLayer;
        }

        void SpriteRendererSetSortingLayer(const ScriptCallContext& context, const EntityRef entity, const i32 layer)
        {
            context.Require<SpriteRendererComponent>(entity).SortingLayer = layer;
        }

        SpriteHandle SpriteRendererGetSprite(const ScriptCallContext& context, const EntityRef entity)
        {
            const Ref<Sprite>& sprite = context.Require<SpriteRendererComponent>(entity).Sprite;
            return SpriteHandle{ sprite ? sprite->GetHandle() : UUID(0) };
        }

        void SpriteRendererSetSprite(const ScriptCallContext& context, const EntityRef entity,
                                     const SpriteHandle sprite)
        {
            auto& spriteRenderer = context.Require<SpriteRendererComponent>(entity);
            if (!sprite.IsSet())
            {
                spriteRenderer.Sprite = nullptr;
                return;
            }

            AssetMetadata metadata;
            if (!AssetRegistry::TryGetMetadata(sprite.Handle, metadata) || metadata.Type != AssetType::Sprite)
                throw ScriptError("SpriteRenderer.SetSprite needs an existing sprite");

            spriteRenderer.Sprite = AssetManager::LoadSprite(sprite.Handle);
        }

        glm::vec4 SpriteRendererGetColor(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<SpriteRendererComponent>(entity).Color;
        }

        void SpriteRendererSetColor(const ScriptCallContext& context, const EntityRef entity, const glm::vec4& color)
        {
            context.Require<SpriteRendererComponent>(entity).Color = color;
        }

        bool SpriteRendererGetFlipX(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<SpriteRendererComponent>(entity).FlipX;
        }

        void SpriteRendererSetFlipX(const ScriptCallContext& context, const EntityRef entity, const bool flip)
        {
            context.Require<SpriteRendererComponent>(entity).FlipX = flip;
        }

        bool SpriteRendererGetFlipY(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<SpriteRendererComponent>(entity).FlipY;
        }

        void SpriteRendererSetFlipY(const ScriptCallContext& context, const EntityRef entity, const bool flip)
        {
            context.Require<SpriteRendererComponent>(entity).FlipY = flip;
        }

        constexpr f32 SmallestFontSize = 1.0f;

        bool TextExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<TextComponent>();
        }

        std::string TextGetValue(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<TextComponent>(entity).Text;
        }

        void TextSetValue(const ScriptCallContext& context, const EntityRef entity, const std::string& value)
        {
            context.Require<TextComponent>(entity).Text = value;
        }

        glm::vec4 TextGetColor(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<TextComponent>(entity).Color;
        }

        void TextSetColor(const ScriptCallContext& context, const EntityRef entity, const glm::vec4& color)
        {
            context.Require<TextComponent>(entity).Color = color;
        }

        f32 TextGetFontSize(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<TextComponent>(entity).FontSize;
        }

        void TextSetFontSize(const ScriptCallContext& context, const EntityRef entity, const f32 size)
        {
            context.Require<TextComponent>(entity).FontSize = std::max(size, SmallestFontSize);
        }

        bool Rigidbody2DExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<Rigidbody2DComponent>();
        }

        Rigidbody2DComponent& RequireBody(const ScriptCallContext& context, const EntityRef entity)
        {
            const Entity target = context.Resolve(entity);
            auto& rigidbody = context.Require<Rigidbody2DComponent>(entity);
            if (!target.IsActiveInHierarchy())
                throw ScriptError("The Rigidbody 2D of '{}' is inactive, activate the entity first", target.GetTag());

            context.RequireScene().GetPhysics().EnsureRuntimeBody(target);
            return rigidbody;
        }

        glm::vec2 Rigidbody2DGetLinearVelocity(const ScriptCallContext& context, const EntityRef entity)
        {
            return RequireBody(context, entity).GetLinearVelocity();
        }

        void Rigidbody2DSetLinearVelocity(const ScriptCallContext& context, const EntityRef entity,
                                          const glm::vec2& velocity)
        {
            RequireBody(context, entity).SetLinearVelocity(velocity);
        }

        void Rigidbody2DApplyForce(const ScriptCallContext& context, const EntityRef entity, const glm::vec2& force)
        {
            RequireBody(context, entity).ApplyForceToCenter(force);
        }

        void Rigidbody2DApplyImpulse(const ScriptCallContext& context, const EntityRef entity,
                                     const glm::vec2& impulse)
        {
            RequireBody(context, entity).ApplyLinearImpulseToCenter(impulse);
        }

        void ApplyBody2DSettings(const ScriptCallContext& context, const EntityRef entity)
        {
            const Entity target = context.Resolve(entity);
            if (target.GetComponent<Rigidbody2DComponent>().HasRuntimeBody())
                context.RequireScene().GetPhysics().RebuildRuntimeBody(target);
        }

        Rigidbody2DComponent::BodyType Rigidbody2DGetBodyType(const ScriptCallContext& context,
                                                              const EntityRef entity)
        {
            return context.Require<Rigidbody2DComponent>(entity).Type;
        }

        void Rigidbody2DSetBodyType(const ScriptCallContext& context, const EntityRef entity,
                                    const Rigidbody2DComponent::BodyType type)
        {
            context.Require<Rigidbody2DComponent>(entity).Type = type;
            ApplyBody2DSettings(context, entity);
        }

        f32 Rigidbody2DGetGravityScale(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Rigidbody2DComponent>(entity).GravityScale;
        }

        void Rigidbody2DSetGravityScale(const ScriptCallContext& context, const EntityRef entity, const f32 scale)
        {
            if (!std::isfinite(scale))
                throw ScriptError("The gravity scale must be a finite number");

            context.Require<Rigidbody2DComponent>(entity).GravityScale = scale;
            ApplyBody2DSettings(context, entity);
        }

        bool Rigidbody2DGetFixedRotation(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<Rigidbody2DComponent>(entity).FixedRotation;
        }

        void Rigidbody2DSetFixedRotation(const ScriptCallContext& context, const EntityRef entity, const bool value)
        {
            context.Require<Rigidbody2DComponent>(entity).FixedRotation = value;
            ApplyBody2DSettings(context, entity);
        }

        RaycastHit2D CastRay(const ScriptCallContext& context, const glm::vec2& origin, const glm::vec2& direction,
                             const f32 maxDistance, const i32 layerMask)
        {
            return context.RequireScene().GetPhysics().Raycast2D(origin, direction, maxDistance,
                                                                static_cast<u32>(layerMask));
        }

        EntityRef PhysicsRaycast(const ScriptCallContext& context, const glm::vec2& origin,
                                 const glm::vec2& direction, const f32 maxDistance, const i32 layerMask)
        {
            const RaycastHit2D hit = CastRay(context, origin, direction, maxDistance, layerMask);
            if (!hit.Hit || !hit.HitEntity.IsValid())
                return {};

            return EntityRef{ hit.HitEntity.GetUUID() };
        }

        glm::vec2 PhysicsRaycastPoint(const ScriptCallContext& context, const glm::vec2& origin,
                                      const glm::vec2& direction, const f32 maxDistance, const i32 layerMask)
        {
            const RaycastHit2D hit = CastRay(context, origin, direction, maxDistance, layerMask);
            if (hit.Hit)
                return hit.Point;

            const f32 length = glm::length(direction);
            return length > 0.0f ? origin + direction / length * maxDistance : origin;
        }

        glm::vec2 PhysicsRaycastNormal(const ScriptCallContext& context, const glm::vec2& origin,
                                       const glm::vec2& direction, const f32 maxDistance, const i32 layerMask)
        {
            const RaycastHit2D hit = CastRay(context, origin, direction, maxDistance, layerMask);
            return hit.Hit ? hit.Normal : glm::vec2(0.0f);
        }

        f32 PhysicsRaycastDistance(const ScriptCallContext& context, const glm::vec2& origin,
                                     const glm::vec2& direction, const f32 maxDistance, const i32 layerMask)
        {
            const RaycastHit2D hit = CastRay(context, origin, direction, maxDistance, layerMask);
            return hit.Hit ? hit.Distance : maxDistance;
        }

        bool AnimatorExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<AnimatorComponent>();
        }

        void AnimatorPlay(const ScriptCallContext& context, const EntityRef entity,
                          const std::string& state, const bool restart)
        {
            if (!context.Require<AnimatorComponent>(entity).Play(state, restart))
            {
                throw ScriptError("Animator.Play: there is no state '{}' (or no controller is assigned)",
                                  state);
            }
        }

        void AnimatorStop(const ScriptCallContext& context, const EntityRef entity)
        {
            context.Require<AnimatorComponent>(entity).Stop();
        }

        bool AnimatorIsPlaying(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<AnimatorComponent>(entity).IsPlaying();
        }

        std::string AnimatorGetState(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<AnimatorComponent>(entity).GetCurrentState();
        }

        f32 AnimatorGetNormalizedTime(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<AnimatorComponent>(entity).GetNormalizedTime();
        }

        f32 AnimatorGetSpeed(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<AnimatorComponent>(entity).Speed;
        }

        void AnimatorSetSpeed(const ScriptCallContext& context, const EntityRef entity, const f32 speed)
        {
            context.Require<AnimatorComponent>(entity).Speed = std::max(0.0f, speed);
        }

        bool InputIsKeyDown(const ScriptCallContext&, const KeyCode key) { return Input::IsKeyDown(key); }
        bool InputIsKeyPressed(const ScriptCallContext&, const KeyCode key) { return Input::IsKeyPressed(key); }
        bool InputIsKeyReleased(const ScriptCallContext&, const KeyCode key) { return Input::IsKeyReleased(key); }

        bool InputIsMouseButtonDown(const ScriptCallContext&, const MouseButton button)
        {
            return Input::IsMouseButtonDown(button);
        }

        bool InputIsMouseButtonPressed(const ScriptCallContext&, const MouseButton button)
        {
            return Input::IsMouseButtonPressed(button);
        }

        bool InputIsMouseButtonReleased(const ScriptCallContext&, const MouseButton button)
        {
            return Input::IsMouseButtonReleased(button);
        }

        glm::vec2 InputGetMousePosition(const ScriptCallContext&) { return Input::GetViewportMousePosition(); }

        glm::vec2 InputGetMouseWorldPosition(const ScriptCallContext& context)
        {
            const Entity cameraEntity = context.RequireScene().GetPrimaryCamera();
            const bool hasCamera = cameraEntity.IsValid();

            const CameraComponent& settings = hasCamera ? cameraEntity.GetComponent<CameraComponent>()
                                                        : DefaultCamera;
            const TransformComponent transform = hasCamera ? cameraEntity.GetRenderTransform()
                                                           : DefaultTransform;

            const glm::vec2 viewportSize = Input::GetViewportSize();
            if (viewportSize.x < 1.0f || viewportSize.y < 1.0f)
                return { transform.Position.x, transform.Position.y };

            const SceneCamera camera = MakeSceneCamera(settings, transform, viewportSize.x / viewportSize.y);
            return ViewportPointToWorld(camera, Input::GetViewportMousePosition(), viewportSize);
        }

        glm::vec2 InputGetMouseDelta(const ScriptCallContext&) { return Input::GetMouseDelta(); }
        glm::vec2 InputGetScrollDelta(const ScriptCallContext&) { return Input::GetScrollDelta(); }
    }

    void RegisterCoreAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&DebugLog>("Debug.Log", "Log", Impure, { "Message" });

        api.Register<&EntityIsValid>("Entity.IsValid", "Is Valid", Pure, { "Entity" });
        api.Register<&EntityGetName>("Entity.GetName", "Get Name", Pure, { "Entity" });
        api.Register<&EntityCreate>("Entity.Create", "Create Entity", Impure, { "Name" });
        api.Register<&EntityInstantiate>("Entity.Instantiate", "Instantiate", Impure, { "Source" });
        api.Register<&EntityFindByName>("Entity.FindByName", "Find By Name", Pure, { "Name" });
        api.Register<&EntityDestroy>("Entity.Destroy", "Destroy", Impure, { "Entity" });
        api.Register<&EntitySetActive>("Entity.SetActive", "Set Active", Impure, { "Entity", "Active" });
        api.Register<&EntityIsActiveSelf>("Entity.IsActiveSelf", "Is Active Self", Pure, { "Entity" });
        api.Register<&EntityIsActiveInHierarchy>("Entity.IsActiveInHierarchy", "Is Active In Hierarchy", Pure, { "Entity" });
        api.Register<&EntityGetParent>("Entity.GetParent", "Get Parent", Pure, { "Entity" });
        api.Register<&EntitySetParent>("Entity.SetParent", "Set Parent", Impure, { "Entity", "Parent", "Keep World Transform" });
        api.Register<&EntityGetChildCount>("Entity.GetChildCount", "Get Child Count", Pure, { "Entity" });
        api.Register<&EntityGetChild>("Entity.GetChild", "Get Child", Pure, { "Entity", "Index" });
        api.RegisterHidden<&EntityAddComponent>("Entity.AddComponent", Impure, { "Entity", "Type" });
        api.RegisterHidden<&EntityRemoveComponent>("Entity.RemoveComponent", Impure, { "Entity", "Type" });

        api.Register<&TransformGetPosition>("Transform.GetPosition", "Get Position", Pure, { "Entity" });
        api.Register<&TransformSetPosition>("Transform.SetPosition", "Set Position", Impure, { "Entity", "Position" });
        api.Register<&TransformGetRotation>("Transform.GetRotation", "Get Rotation 2D", Pure, { "Entity" });
        api.Register<&TransformSetRotation>("Transform.SetRotation", "Set Rotation 2D", Impure, { "Entity", "Rotation" });
        api.Register<&TransformGetScale>("Transform.GetScale", "Get Scale 2D", Pure, { "Entity" });
        api.Register<&TransformSetScale>("Transform.SetScale", "Set Scale 2D", Impure, { "Entity", "Scale" });
        api.Register<&TransformGetLocalPosition>("Transform.GetLocalPosition", "Get Local Position", Pure, { "Entity" });
        api.Register<&TransformSetLocalPosition>("Transform.SetLocalPosition", "Set Local Position", Impure, { "Entity", "Position" });
        api.Register<&TransformGetLocalRotation>("Transform.GetLocalRotation", "Get Local Rotation 2D", Pure, { "Entity" });
        api.Register<&TransformSetLocalRotation>("Transform.SetLocalRotation", "Set Local Rotation 2D", Impure, { "Entity", "Rotation" });
        api.Register<&TransformGetLocalScale>("Transform.GetLocalScale", "Get Local Scale 2D", Pure, { "Entity" });
        api.Register<&TransformSetLocalScale>("Transform.SetLocalScale", "Set Local Scale 2D", Impure, { "Entity", "Scale" });
        api.Register<&TransformGetRotation3D>("Transform.GetRotation3D", "Get Rotation", Pure, { "Entity" });
        api.Register<&TransformSetRotation3D>("Transform.SetRotation3D", "Set Rotation", Impure, { "Entity", "Rotation" });
        api.Register<&TransformGetEulerAngles>("Transform.GetEulerAngles", "Get Euler Angles", Pure, { "Entity" });
        api.Register<&TransformSetEulerAngles>("Transform.SetEulerAngles", "Set Euler Angles", Impure, { "Entity", "Degrees" });
        api.Register<&TransformGetScale3D>("Transform.GetScale3D", "Get Scale", Pure, { "Entity" });
        api.Register<&TransformSetScale3D>("Transform.SetScale3D", "Set Scale", Impure, { "Entity", "Scale" });
        api.Register<&TransformGetLocalRotation3D>("Transform.GetLocalRotation3D", "Get Local Rotation", Pure, { "Entity" });
        api.Register<&TransformSetLocalRotation3D>("Transform.SetLocalRotation3D", "Set Local Rotation", Impure, { "Entity", "Rotation" });
        api.Register<&TransformGetLocalScale3D>("Transform.GetLocalScale3D", "Get Local Scale", Pure, { "Entity" });
        api.Register<&TransformSetLocalScale3D>("Transform.SetLocalScale3D", "Set Local Scale", Impure, { "Entity", "Scale" });
        api.Register<&TransformGetForward>("Transform.GetForward", "Get Forward", Pure, { "Entity" });
        api.Register<&TransformGetRenderPosition>("Transform.GetRenderPosition", "Get Render Position", Pure, { "Entity" });
        api.Register<&TransformGetRenderRotation>("Transform.GetRenderRotation", "Get Render Rotation", Pure, { "Entity" });

        api.Register<&SpriteRendererExists>("SpriteRenderer.Exists", "Has Sprite Renderer", Pure, { "Entity" });
        api.Register<&SpriteRendererGetSortingLayer>("SpriteRenderer.GetSortingLayer", "Get Sorting Layer", Pure, { "Entity" });
        api.Register<&SpriteRendererSetSortingLayer>("SpriteRenderer.SetSortingLayer", "Set Sorting Layer", Impure, { "Entity", "Layer" });
        api.Register<&SpriteRendererGetSprite>("SpriteRenderer.GetSprite", "Get Sprite", Pure, { "Entity" });
        api.Register<&SpriteRendererSetSprite>("SpriteRenderer.SetSprite", "Set Sprite", Impure, { "Entity", "Sprite" });
        api.Register<&SpriteRendererGetColor>("SpriteRenderer.GetColor", "Get Sprite Color", Pure, { "Entity" });
        api.Register<&SpriteRendererSetColor>("SpriteRenderer.SetColor", "Set Sprite Color", Impure, { "Entity", "Color" });
        api.Register<&SpriteRendererGetFlipX>("SpriteRenderer.GetFlipX", "Get Flip X", Pure, { "Entity" });
        api.Register<&SpriteRendererSetFlipX>("SpriteRenderer.SetFlipX", "Set Flip X", Impure, { "Entity", "Flip" });
        api.Register<&SpriteRendererGetFlipY>("SpriteRenderer.GetFlipY", "Get Flip Y", Pure, { "Entity" });
        api.Register<&SpriteRendererSetFlipY>("SpriteRenderer.SetFlipY", "Set Flip Y", Impure, { "Entity", "Flip" });

        api.Register<&TextExists>("Text.Exists", "Has Text", Pure, { "Entity" });
        api.Register<&TextGetValue>("Text.GetValue", "Get Text", Pure, { "Entity" });
        api.Register<&TextSetValue>("Text.SetValue", "Set Text", Impure, { "Entity", "Text" });
        api.Register<&TextGetColor>("Text.GetColor", "Get Text Color", Pure, { "Entity" });
        api.Register<&TextSetColor>("Text.SetColor", "Set Text Color", Impure, { "Entity", "Color" });
        api.Register<&TextGetFontSize>("Text.GetFontSize", "Get Font Size", Pure, { "Entity" });
        api.Register<&TextSetFontSize>("Text.SetFontSize", "Set Font Size", Impure, { "Entity", "Size" });

        api.Register<&Rigidbody2DExists>("Rigidbody2D.Exists", "Has Rigidbody 2D", Pure, { "Entity" });
        api.Register<&Rigidbody2DGetLinearVelocity>("Rigidbody2D.GetLinearVelocity", "Get Linear Velocity", Pure, { "Entity" });
        api.Register<&Rigidbody2DSetLinearVelocity>("Rigidbody2D.SetLinearVelocity", "Set Linear Velocity", Impure, { "Entity", "Velocity" });
        api.Register<&Rigidbody2DApplyForce>("Rigidbody2D.ApplyForce", "Apply Force", Impure, { "Entity", "Force" });
        api.Register<&Rigidbody2DApplyImpulse>("Rigidbody2D.ApplyImpulse", "Apply Impulse", Impure, { "Entity", "Impulse" });
        api.Register<&Rigidbody2DGetBodyType>("Rigidbody2D.GetBodyType", "Get Body Type 2D", Pure, { "Entity" });
        api.Register<&Rigidbody2DSetBodyType>("Rigidbody2D.SetBodyType", "Set Body Type 2D", Impure, { "Entity", "Type" });
        api.Register<&Rigidbody2DGetGravityScale>("Rigidbody2D.GetGravityScale", "Get Gravity Scale 2D", Pure, { "Entity" });
        api.Register<&Rigidbody2DSetGravityScale>("Rigidbody2D.SetGravityScale", "Set Gravity Scale 2D", Impure, { "Entity", "Scale" });
        api.Register<&Rigidbody2DGetFixedRotation>("Rigidbody2D.GetFixedRotation", "Get Fixed Rotation 2D", Pure, { "Entity" });
        api.Register<&Rigidbody2DSetFixedRotation>("Rigidbody2D.SetFixedRotation", "Set Fixed Rotation 2D", Impure, { "Entity", "Fixed" });

        api.Register<&PhysicsRaycast>("Physics.Raycast", "Raycast", Pure, { "Origin", "Direction", "Max Distance", "Layer Mask" });
        api.Register<&PhysicsRaycastPoint>("Physics.RaycastPoint", "Raycast Point", Pure, { "Origin", "Direction", "Max Distance", "Layer Mask" });
        api.Register<&PhysicsRaycastNormal>("Physics.RaycastNormal", "Raycast Normal", Pure, { "Origin", "Direction", "Max Distance", "Layer Mask" });
        api.Register<&PhysicsRaycastDistance>("Physics.RaycastDistance", "Raycast Distance", Pure, { "Origin", "Direction", "Max Distance", "Layer Mask" });

        api.Register<&AnimatorExists>("Animator.Exists", "Has Animator", Pure, { "Entity" });
        api.Register<&AnimatorPlay>("Animator.Play", "Play Animation", Impure, { "Entity", "State", "Restart" });
        api.Register<&AnimatorStop>("Animator.Stop", "Stop Animation", Impure, { "Entity" });
        api.Register<&AnimatorIsPlaying>("Animator.IsPlaying", "Is Animation Playing", Pure, { "Entity" });
        api.Register<&AnimatorGetState>("Animator.GetState", "Get Animation State", Pure, { "Entity" });
        api.Register<&AnimatorGetNormalizedTime>("Animator.GetNormalizedTime", "Get Animation Progress", Pure, { "Entity" });
        api.Register<&AnimatorGetSpeed>("Animator.GetSpeed", "Get Animator Speed", Pure, { "Entity" });
        api.Register<&AnimatorSetSpeed>("Animator.SetSpeed", "Set Animator Speed", Impure, { "Entity", "Speed" });

        api.Register<&PrefabInstantiate>("Prefab.Instantiate", "Instantiate Prefab", Impure, { "Prefab" });
        api.Register<&PrefabInstantiateAt>("Prefab.InstantiateAt", "Instantiate Prefab At", Impure, { "Prefab", "Position" });
        api.Register<&PrefabInstantiateAsChild>("Prefab.InstantiateAsChild", "Instantiate Prefab As Child", Impure, { "Prefab", "Parent" });

        api.Register<&SceneLoad>("Scene.Load", "Load Scene", Impure, { "Scene" });
        api.Register<&SceneLoadByName>("Scene.LoadByName", "Load Scene By Name", Impure, { "Name" });

        api.Register<&InputIsKeyDown>("Input.IsKeyDown", "Is Key Down", Pure, { "Key" });
        api.Register<&InputIsKeyPressed>("Input.IsKeyPressed", "Is Key Pressed", Pure, { "Key" });
        api.Register<&InputIsKeyReleased>("Input.IsKeyReleased", "Is Key Released", Pure, { "Key" });
        api.Register<&InputIsMouseButtonDown>("Input.IsMouseButtonDown", "Is Mouse Button Down", Pure, { "Button" });
        api.Register<&InputIsMouseButtonPressed>("Input.IsMouseButtonPressed", "Is Mouse Button Pressed", Pure, { "Button" });
        api.Register<&InputIsMouseButtonReleased>("Input.IsMouseButtonReleased", "Is Mouse Button Released", Pure, { "Button" });
        api.Register<&InputGetMousePosition>("Input.GetMousePosition", "Get Mouse Position", Pure);
        api.Register<&InputGetMouseWorldPosition>("Input.GetMouseWorldPosition", "Get Mouse World Position", Pure);
        api.Register<&InputGetMouseDelta>("Input.GetMouseDelta", "Get Mouse Delta", Pure);
        api.Register<&InputGetScrollDelta>("Input.GetScrollDelta", "Get Scroll Delta", Pure);

        RegisterTilemapAPI(api);
    }
}
