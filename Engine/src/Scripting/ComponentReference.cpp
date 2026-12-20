#include "Engine/Scripting/ComponentReference.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/ScenePhysics.h"

#include <algorithm>
#include <array>

namespace ByteForge
{
    namespace
    {
        struct BuiltInComponentType
        {
            std::string_view Name;
            bool (*Has)(Entity);
            void (*Add)(Entity) = nullptr;
            void (*Remove)(Entity) = nullptr;
        };

        template<typename T>
        bool Has(const Entity entity) { return entity.HasComponent<T>(); }

        template<typename T>
        void Add(const Entity entity)
        {
            if (!entity.HasComponent<T>())
                entity.AddComponent<T>();
        }

        template<typename T>
        void AddUI(const Entity entity)
        {
            Add<RectTransformComponent>(entity);
            Add<T>(entity);
        }

        template<typename T>
        void Remove(const Entity entity)
        {
            if (entity.HasComponent<T>())
                entity.RemoveComponent<T>();
        }

        template<typename T>
        constexpr BuiltInComponentType Describe(const std::string_view name)
        {
            return { name, &Has<T>, &Add<T>, &Remove<T> };
        }

        template<typename T>
        constexpr BuiltInComponentType DescribeUI(const std::string_view name)
        {
            return { name, &Has<T>, &AddUI<T>, &Remove<T> };
        }

        template<typename T>
        void AddCollider(const Entity entity)
        {
            if (entity.HasComponent<T>()) return;

            entity.AddComponent<T>();
            entity.GetScene().GetPhysics().OnCollidersChanged(entity);
        }

        template<typename T>
        void RemoveCollider(const Entity entity)
        {
            if (!entity.HasComponent<T>()) return;

            entity.RemoveComponent<T>();
            entity.GetScene().GetPhysics().OnCollidersChanged(entity);
        }

        template<typename T>
        constexpr BuiltInComponentType DescribeCollider(const std::string_view name)
        {
            return { name, &Has<T>, &AddCollider<T>, &RemoveCollider<T> };
        }

        constexpr std::array BuiltInTypes{
            BuiltInComponentType{ "ByteForge.Transform", &Has<TransformComponent> },
            BuiltInComponentType{ "ByteForge.RectTransform", &Has<RectTransformComponent>, &Add<RectTransformComponent> },
            Describe<CameraComponent>("ByteForge.Camera"),
            Describe<Light2DComponent>("ByteForge.Light2D"),
            Describe<Light3DComponent>("ByteForge.Light3D"),
            Describe<SpriteRendererComponent>("ByteForge.SpriteRenderer"),
            Describe<MeshRendererComponent>("ByteForge.MeshRenderer"),
            Describe<Rigidbody2DComponent>("ByteForge.Rigidbody2D"),
            Describe<Rigidbody3DComponent>("ByteForge.Rigidbody3D"),
            Describe<CharacterController3DComponent>("ByteForge.CharacterController3D"),
            DescribeCollider<BoxCollider2DComponent>("ByteForge.BoxCollider2D"),
            DescribeCollider<CircleCollider2DComponent>("ByteForge.CircleCollider2D"),
            DescribeCollider<BoxCollider3DComponent>("ByteForge.BoxCollider3D"),
            DescribeCollider<SphereCollider3DComponent>("ByteForge.SphereCollider3D"),
            DescribeCollider<CapsuleCollider3DComponent>("ByteForge.CapsuleCollider3D"),
            DescribeCollider<ConvexHullCollider3DComponent>("ByteForge.ConvexHullCollider3D"),
            DescribeCollider<MeshCollider3DComponent>("ByteForge.MeshCollider3D"),
            Describe<AudioSourceComponent>("ByteForge.AudioSource"),
            Describe<AnimatorComponent>("ByteForge.Animator"),
            Describe<TilemapComponent>("ByteForge.Tilemap"),
            Describe<ParticleEmitterComponent>("ByteForge.ParticleEmitter"),
            DescribeUI<TextComponent>("ByteForge.Text"),
            DescribeUI<ButtonComponent>("ByteForge.Button"),
            DescribeUI<ImageComponent>("ByteForge.Image")
        };

        const BuiltInComponentType* FindBuiltIn(const std::string_view name)
        {
            const auto it = std::ranges::find(BuiltInTypes, name, &BuiltInComponentType::Name);
            return it != BuiltInTypes.end() ? &*it : nullptr;
        }
    }

    bool HasComponentType(const Entity entity, const std::string_view typeName)
    {
        if (!entity.IsValid())
            return false;

        if (const BuiltInComponentType* type = FindBuiltIn(typeName))
            return type->Has(entity);

        const auto* scripts = entity.TryGetComponent<ScriptComponent>();
        return scripts != nullptr && std::ranges::any_of(scripts->Scripts, [typeName](const ScriptEntry& script)
        {
            return script.ClassName == typeName;
        });
    }

    std::string_view ComponentTypeLabel(const std::string_view typeName)
    {
        const usize split = typeName.find_last_of(".+");
        return split == std::string_view::npos ? typeName : typeName.substr(split + 1);
    }

    bool IsBuiltInComponent(const std::string_view typeName) { return FindBuiltIn(typeName) != nullptr; }

    bool IsRemovableComponent(const std::string_view typeName)
    {
        const BuiltInComponentType* type = FindBuiltIn(typeName);
        return type != nullptr && type->Remove != nullptr;
    }

    bool AddBuiltInComponent(const Entity entity, const std::string_view typeName)
    {
        const BuiltInComponentType* type = FindBuiltIn(typeName);
        if (type == nullptr || type->Add == nullptr)
            return false;

        type->Add(entity);
        return true;
    }

    void RemoveBuiltInComponent(const Entity entity, const std::string_view typeName)
    {
        const BuiltInComponentType* type = FindBuiltIn(typeName);
        if (type != nullptr && type->Remove != nullptr)
            type->Remove(entity);
    }
}
