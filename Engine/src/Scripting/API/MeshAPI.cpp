#include "Scripting/API/MeshAPI.h"
#include "Engine/Scripting/API/ScriptAPI.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Renderer/MeshPrimitives.h"

namespace ByteForge
{
    namespace Detail
    {
        inline constexpr auto PrimitiveShapeValues = ReflectScriptEnumValues<PrimitiveShape>();
    }

    template<>
    struct ScriptEnumOf<PrimitiveShape>
    {
        static constexpr ScriptEnum Value{ "Primitive Shape", Detail::PrimitiveShapeValues };
    };

    namespace
    {
        constexpr i32 MaxMaterialSlots = 256;

        usize RequireSlot(const i32 slot)
        {
            if (slot < 0 || slot >= MaxMaterialSlots)
                throw ScriptError("Material slot {} is out of range (0 to {})", slot, MaxMaterialSlots - 1);
            return static_cast<usize>(slot);
        }

        void RequireAsset(const UUID handle, const AssetType type, const char* function)
        {
            AssetMetadata metadata;
            if (handle.IsSet() && (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != type))
                throw ScriptError("{} needs an existing {}", function, AssetTypeToString(type));
        }

        bool MeshRendererExists(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Resolve(entity).HasComponent<MeshRendererComponent>();
        }

        PrimitiveShape MeshRendererGetShape(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<MeshRendererComponent>(entity).Shape;
        }

        void MeshRendererSetShape(const ScriptCallContext& context, const EntityRef entity, const PrimitiveShape shape)
        {
            auto& meshRenderer = context.Require<MeshRendererComponent>(entity);
            meshRenderer.Shape = shape;
            meshRenderer.Mesh = UUID(0);
        }

        MeshHandle MeshRendererGetMesh(const ScriptCallContext& context, const EntityRef entity)
        {
            return MeshHandle{ context.Require<MeshRendererComponent>(entity).Mesh };
        }

        void MeshRendererSetMesh(const ScriptCallContext& context, const EntityRef entity, const MeshHandle mesh)
        {
            auto& meshRenderer = context.Require<MeshRendererComponent>(entity);
            RequireAsset(mesh.Handle, AssetType::Mesh, "MeshRenderer.SetMesh");
            meshRenderer.Mesh = mesh.Handle;
        }

        MaterialHandle MeshRendererGetMaterial(const ScriptCallContext& context, const EntityRef entity,
                                               const i32 slot)
        {
            return MaterialHandle{ context.Require<MeshRendererComponent>(entity).GetMaterial(RequireSlot(slot)) };
        }

        void MeshRendererSetMaterial(const ScriptCallContext& context, const EntityRef entity, const i32 slot,
                                     const MaterialHandle material)
        {
            auto& meshRenderer = context.Require<MeshRendererComponent>(entity);
            RequireAsset(material.Handle, AssetType::Material, "MeshRenderer.SetMaterial");
            meshRenderer.SetMaterial(RequireSlot(slot), material.Handle);
        }

        glm::vec4 MeshRendererGetColor(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<MeshRendererComponent>(entity).Color;
        }

        void MeshRendererSetColor(const ScriptCallContext& context, const EntityRef entity, const glm::vec4& color)
        {
            context.Require<MeshRendererComponent>(entity).Color = color;
        }

        template<bool MeshRendererComponent::* Value>
        bool MeshRendererGetFlag(const ScriptCallContext& context, const EntityRef entity)
        {
            return context.Require<MeshRendererComponent>(entity).*Value;
        }

        template<bool MeshRendererComponent::* Value>
        void MeshRendererSetFlag(const ScriptCallContext& context, const EntityRef entity, const bool value)
        {
            context.Require<MeshRendererComponent>(entity).*Value = value;
        }
    }

    void RegisterMeshAPI(ScriptAPI& api)
    {
        using enum ScriptPurity;

        api.Register<&MeshRendererExists>("MeshRenderer.Exists", "Has Mesh Renderer", Pure, { "Entity" });
        api.Register<&MeshRendererGetShape>("MeshRenderer.GetShape", "Get Mesh Shape", Pure, { "Entity" });
        api.Register<&MeshRendererSetShape>("MeshRenderer.SetShape", "Set Mesh Shape", Impure, { "Entity", "Shape" });
        api.Register<&MeshRendererGetMesh>("MeshRenderer.GetMesh", "Get Mesh", Pure, { "Entity" });
        api.Register<&MeshRendererSetMesh>("MeshRenderer.SetMesh", "Set Mesh", Impure, { "Entity", "Mesh" });
        api.Register<&MeshRendererGetMaterial>("MeshRenderer.GetMaterial", "Get Mesh Material", Pure, { "Entity", "Slot" });
        api.Register<&MeshRendererSetMaterial>("MeshRenderer.SetMaterial", "Set Mesh Material", Impure, { "Entity", "Slot", "Material" });
        api.Register<&MeshRendererGetColor>("MeshRenderer.GetColor", "Get Mesh Color", Pure, { "Entity" });
        api.Register<&MeshRendererSetColor>("MeshRenderer.SetColor", "Set Mesh Color", Impure, { "Entity", "Color" });
        api.Register<&MeshRendererGetFlag<&MeshRendererComponent::CastShadows>>("MeshRenderer.GetCastShadows", "Get Mesh Casts Shadows", Pure, { "Entity" });
        api.Register<&MeshRendererSetFlag<&MeshRendererComponent::CastShadows>>("MeshRenderer.SetCastShadows", "Set Mesh Casts Shadows", Impure, { "Entity", "Cast Shadows" });
        api.Register<&MeshRendererGetFlag<&MeshRendererComponent::ReceiveShadows>>("MeshRenderer.GetReceiveShadows", "Get Mesh Receives Shadows", Pure, { "Entity" });
        api.Register<&MeshRendererSetFlag<&MeshRendererComponent::ReceiveShadows>>("MeshRenderer.SetReceiveShadows", "Set Mesh Receives Shadows", Impure, { "Entity", "Receive Shadows" });
    }
}
