#include "Scripting/API/UIAPI.h"

#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneRuntime.h"
#include "Engine/Scripting/API/ScriptAPI.h"
#include "Engine/Input/Input.h"
#include "Engine/UI/GameUI.h"

namespace ByteForge
{
    namespace
    {
        bool RectTransformExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<RectTransformComponent>();
        }

        template<glm::vec2 RectTransformComponent::* Value>
        glm::vec2 RectTransformGet(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<RectTransformComponent>(entity).*Value;
        }

        template<glm::vec2 RectTransformComponent::* Value>
        void RectTransformSet(const ScriptCallContext& context, const EntityRef entity, const glm::vec2& value)
        {
            context.Require<RectTransformComponent>(entity).*Value = value;
        }

        void RectTransformMoveToScreen(const ScriptCallContext& context,
                                       const EntityRef entity, const glm::vec2& point)
        {
            static_cast<void>(context.Require<RectTransformComponent>(entity));

            const glm::vec2 viewSize = Input::GetViewportSize();
            if (viewSize.x < 1.0f || viewSize.y < 1.0f) return;

            const Entity element = context.Resolve(entity);
            if (!GameUI::MoveToPoint(element, point, viewSize, Input::GetViewportPixelSize()))
                throw ScriptError("'{}' is not inside a canvas", element.GetTag());
        }

        bool ButtonExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<ButtonComponent>();
        }

        bool ButtonIsInteractable(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<ButtonComponent>(entity).Interactable;
        }

        void ButtonSetInteractable(const ScriptCallContext& context, const EntityRef entity, const bool interactable)
        {
            context.Require<ButtonComponent>(entity).Interactable = interactable;
        }

        void ButtonClick(const ScriptCallContext& context, const EntityRef entity)
        {
            static_cast<void>(context.Require<ButtonComponent>(entity));

            SceneRuntime* runtime = context.RequireScene().GetRuntime();
            if (runtime == nullptr)
                throw ScriptError("The scene is not running");

            runtime->ClickButton(context.Resolve(entity));
        }

        template<glm::vec4 ButtonComponent::* Color>
        glm::vec4 ButtonGetColor(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<ButtonComponent>(entity).*Color;
        }

        template<glm::vec4 ButtonComponent::* Color>
        void ButtonSetColor(const ScriptCallContext& context, const EntityRef entity, const glm::vec4& color)
        {
            context.Require<ButtonComponent>(entity).*Color = color;
        }

        bool ImageExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<ImageComponent>();
        }

        glm::vec4 ImageGetColor(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<ImageComponent>(entity).Color;
        }

        void ImageSetColor(const ScriptCallContext& context, const EntityRef entity, const glm::vec4& color)
        {
            context.Require<ImageComponent>(entity).Color = color;
        }

        SpriteHandle ImageGetSprite(const ScriptCallContext& context, const EntityRef entity)
        {
            const Ref<Sprite>& sprite = context.Require<ImageComponent>(entity).Sprite;
            return SpriteHandle{ sprite ? sprite->GetHandle() : UUID(0) };
        }

        void ImageSetSprite(const ScriptCallContext& context, const EntityRef entity, const SpriteHandle sprite)
        {
            auto& image = context.Require<ImageComponent>(entity);
            if (!sprite.IsSet())
            {
                image.Sprite = nullptr;
                return;
            }

            AssetMetadata metadata;
            if (!AssetRegistry::TryGetMetadata(sprite.Handle, metadata) || metadata.Type != AssetType::Sprite)
                throw ScriptError("Image.SetSprite needs an existing sprite");

            image.Sprite = AssetManager::LoadSprite(sprite.Handle);
        }
    }

    void RegisterUIAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&RectTransformExists>("RectTransform.Exists", "Has Rect Transform", Pure, { "Entity" });
        api.Register<&RectTransformGet<&RectTransformComponent::Position>>("RectTransform.GetPosition", "Get UI Position", Pure, { "Entity" });
        api.Register<&RectTransformSet<&RectTransformComponent::Position>>("RectTransform.SetPosition", "Set UI Position", Impure, { "Entity", "Position" });
        api.Register<&RectTransformGet<&RectTransformComponent::Size>>("RectTransform.GetSize", "Get UI Size", Pure, { "Entity" });
        api.Register<&RectTransformSet<&RectTransformComponent::Size>>("RectTransform.SetSize", "Set UI Size", Impure, { "Entity", "Size" });
        api.Register<&RectTransformGet<&RectTransformComponent::AnchorMin>>("RectTransform.GetAnchorMin", "Get Anchor Min", Pure, { "Entity" });
        api.Register<&RectTransformSet<&RectTransformComponent::AnchorMin>>("RectTransform.SetAnchorMin", "Set Anchor Min", Impure, { "Entity", "Anchor" });
        api.Register<&RectTransformGet<&RectTransformComponent::AnchorMax>>("RectTransform.GetAnchorMax", "Get Anchor Max", Pure, { "Entity" });
        api.Register<&RectTransformSet<&RectTransformComponent::AnchorMax>>("RectTransform.SetAnchorMax", "Set Anchor Max", Impure, { "Entity", "Anchor" });
        api.Register<&RectTransformGet<&RectTransformComponent::Pivot>>("RectTransform.GetPivot", "Get Pivot", Pure, { "Entity" });
        api.Register<&RectTransformSet<&RectTransformComponent::Pivot>>("RectTransform.SetPivot", "Set Pivot", Impure, { "Entity", "Pivot" });
        api.Register<&RectTransformMoveToScreen>("RectTransform.MoveToScreen", "Move To Screen", Impure, { "Entity", "Point" });

        api.Register<&ButtonExists>("Button.Exists", "Has Button", Pure, { "Entity" });
        api.Register<&ButtonIsInteractable>("Button.IsInteractable", "Is Interactable", Pure, { "Entity" });
        api.Register<&ButtonSetInteractable>("Button.SetInteractable", "Set Interactable", Impure, { "Entity", "Interactable" });
        api.Register<&ButtonClick>("Button.Click", "Click Button", Impure, { "Entity" });

        api.Register<&ButtonGetColor<&ButtonComponent::NormalColor>>("Button.GetNormalColor", "Get Normal Color", Pure, { "Entity" });
        api.Register<&ButtonSetColor<&ButtonComponent::NormalColor>>("Button.SetNormalColor", "Set Normal Color", Impure, { "Entity", "Color" });
        api.Register<&ButtonGetColor<&ButtonComponent::HoveredColor>>("Button.GetHoveredColor", "Get Hovered Color", Pure, { "Entity" });
        api.Register<&ButtonSetColor<&ButtonComponent::HoveredColor>>("Button.SetHoveredColor", "Set Hovered Color", Impure, { "Entity", "Color" });
        api.Register<&ButtonGetColor<&ButtonComponent::PressedColor>>("Button.GetPressedColor", "Get Pressed Color", Pure, { "Entity" });
        api.Register<&ButtonSetColor<&ButtonComponent::PressedColor>>("Button.SetPressedColor", "Set Pressed Color", Impure, { "Entity", "Color" });
        api.Register<&ButtonGetColor<&ButtonComponent::DisabledColor>>("Button.GetDisabledColor", "Get Disabled Color", Pure, { "Entity" });
        api.Register<&ButtonSetColor<&ButtonComponent::DisabledColor>>("Button.SetDisabledColor", "Set Disabled Color", Impure, { "Entity", "Color" });

        api.Register<&ImageExists>("Image.Exists", "Has Image", Pure, { "Entity" });
        api.Register<&ImageGetColor>("Image.GetColor", "Get Image Color", Pure, { "Entity" });
        api.Register<&ImageSetColor>("Image.SetColor", "Set Image Color", Impure, { "Entity", "Color" });
        api.Register<&ImageGetSprite>("Image.GetSprite", "Get Image Sprite", Pure, { "Entity" });
        api.Register<&ImageSetSprite>("Image.SetSprite", "Set Image Sprite", Impure, { "Entity", "Sprite" });
    }
}
