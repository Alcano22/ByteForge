#include "Editor/Previews/PreviewScene.h"

#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/Model.h>
#include <Engine/Assets/Prefab.h>
#include <Engine/Math/AABB.h>
#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <variant>

namespace ByteForge
{
    bool PreviewScene::Supports(const AssetType type)
    {
        switch (type)
        {
            case AssetType::Model:
            case AssetType::Mesh:
            case AssetType::Material:
            case AssetType::Prefab:
                return true;
            default:
                return false;
        }
    }

    std::optional<UUID> PreviewScene::FindModel(const AssetMetadata& metadata)
    {
        if (metadata.Type == AssetType::Model)
            return metadata.Handle;

        if (metadata.Type != AssetType::Mesh && metadata.Type != AssetType::Material)
            return std::nullopt;

        AssetMetadata parent;
        if (!metadata.Parent.IsSet() || !AssetRegistry::TryGetMetadata(metadata.Parent, parent) ||
            parent.Type != AssetType::Model)
            return std::nullopt;

        return metadata.Parent;
    }

    Result<Scope<PreviewScene>> PreviewScene::Create(const AssetMetadata& metadata, const PrimitiveShape materialShape)
    {
        Scope<PreviewScene> preview(new PreviewScene());
        preview->AddStudioLight();

        if (const Result<void> filled = preview->Fill(metadata, materialShape); !filled)
            return Unexpected(filled.error());

        preview->Measure();
        return preview;
    }

    bool PreviewScene::IsReady() const
    {
        for (const Ref<MaterialAsset>& material : m_Materials)
        {
            for (const auto& [name, value] : material->GetData().Parameters)
            {
                const auto* texture = std::get_if<MaterialTexture>(&value);
                if (texture == nullptr || !texture->Handle.IsSet()) continue;

                const TextureAsset* asset = material->FindTexture(texture->Handle);
                if (asset != nullptr && asset->GetState() == AssetLoadState::Loading)
                    return false;
            }
        }
        return true;
    }

    void PreviewScene::PlaceCamera(PerspectiveCamera& camera, const f32 yaw, const f32 pitch,
                                   const f32 zoom, const f32 aspect) const
    {
        const f32 distance = m_Radius / std::sin(FieldOfView * 0.5f) * zoom;
        const glm::vec3 direction(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));

        const f32 nearPlane = std::max({ distance - m_Radius * 1.5f, m_Radius * 0.01f, 0.001f });
        const f32 farPlane = distance + m_Radius * 4.0f;

        camera.SetProjection(FieldOfView, std::max(aspect, 0.01f), nearPlane, farPlane);
        camera.SetPosition(m_Center + direction * distance);
        camera.LookAt(m_Center);
    }

    Result<void> PreviewScene::Fill(const AssetMetadata& metadata, const PrimitiveShape materialShape)
    {
        const UUID handle = metadata.Handle;

        switch (metadata.Type)
        {
            case AssetType::Model:
            {
                const Ref<const ModelData> data = AssetManager::LoadModel(handle);
                if (!data || data->Nodes.empty())
                    return Unexpected("This model has nothing to show");

                CreateModelEntities(m_Scene, handle, *data, "Model");
                return {};
            }

            case AssetType::Mesh:
                m_Scene.CreateEntity("Mesh").AddComponent<MeshRendererComponent>().Mesh = handle;
                return {};

            case AssetType::Material:
            {
                const Ref<ShaderAsset> shader = AssetManager::Load<MaterialAsset>(handle)->GetShader();
                if (shader && shader->GetDomain() == ShaderDomain::Sprite)
                    return Unexpected("Sprite materials have no 3D preview");

                auto& renderer = m_Scene.CreateEntity("Material").AddComponent<MeshRendererComponent>();
                renderer.Shape = materialShape;
                renderer.Materials = { handle };
                return {};
            }

            case AssetType::Prefab:
                if (const Result<Entity> instance = Prefab::Instantiate(m_Scene, handle); !instance)
                    return Unexpected("Cannot show the prefab: {}", instance.error());
                return {};

            default:
                return Unexpected("{} assets have no 3D preview", AssetTypeToString(metadata.Type));
        }
    }

    void PreviewScene::AddStudioLight()
    {
        const Entity light = m_Scene.CreateEntity("Studio Light");

        const glm::vec3 direction = glm::normalize(glm::vec3(-0.4f, -1.0f, -0.6f));
        light.GetComponent<TransformComponent>().Rotation = glm::quatLookAt(direction, glm::vec3(0.0f, 1.0f, 0.0f));

        auto& component = light.AddComponent<Light3DComponent>();
        component.Type = Light3DType::Directional;
        component.CastShadows = true;
    }

    void PreviewScene::Measure()
    {
        std::unordered_set<UUID> materials;
        AABB bounds{ .Min = glm::vec3(std::numeric_limits<f32>::max()),
                     .Max = glm::vec3(std::numeric_limits<f32>::lowest()) };

        m_Scene.Each<MeshRendererComponent>([&](const Entity entity, const MeshRendererComponent& renderer)
        {
            AABB local{ .Min = glm::vec3(-0.5f), .Max = glm::vec3(0.5f) };

            if (renderer.Mesh.IsSet())
            {
                const Ref<Mesh> mesh = AssetManager::LoadMesh(renderer.Mesh);
                if (!mesh) return;

                local = { .Min = mesh->GetBoundsMin(), .Max = mesh->GetBoundsMax() };
                m_Stats.Vertices += mesh->GetVertexCount();
                m_Stats.Triangles += mesh->GetIndexBuffer() ? mesh->GetIndexBuffer()->GetCount() / 3 : 0;
                m_Stats.Submeshes += mesh->GetSubmeshes().size();

                for (const UUID material : AssetManager::GetMeshMaterials(renderer.Mesh))
                {
                    if (material.IsSet())
                        materials.insert(material);
                }
            }

            for (const UUID material : renderer.Materials)
            {
                if (material.IsSet())
                    materials.insert(material);
            }

            ++m_Stats.Meshes;
            const AABB world = TransformBounds(local, entity.GetWorldTransform().GetMatrix());
            bounds.Min = glm::min(bounds.Min, world.Min);
            bounds.Max = glm::max(bounds.Max, world.Max);
        });

        m_Stats.Materials = materials.size();
        for (const UUID material : materials)
            m_Materials.push_back(AssetManager::Load<MaterialAsset>(material));

        if (m_Stats.Meshes == 0) return;

        m_Stats.Size = bounds.Max - bounds.Min;
        m_Center = (bounds.Min + bounds.Max) * 0.5f;
        m_Radius = std::max(glm::length(m_Stats.Size) * 0.5f, 0.01f);
    }
}
