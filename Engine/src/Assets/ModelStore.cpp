#include "Assets/ModelStore.h"
#include "Assets/AssetStores.h"

#include "Engine/Assets/AssetManager.h"
#include "Engine/Assets/AssetRegistry.h"
#include "Engine/Assets/ShaderAsset.h"
#include "Engine/Core/JobSystem.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/Utf8.h"
#include "Engine/Renderer/Mesh.h"

#include <chrono>
#include <optional>
#include <utility>

namespace ByteForge
{
    namespace
    {
        Result<ModelData> ReadModel(const AssetMetadata& metadata)
        {
            const Result<std::vector<std::byte>> file = AssetRegistry::ReadFile(metadata.Path);
            if (!file)
                return Unexpected(file.error());

            const fs::path directory = metadata.Path.parent_path();
            const auto* settings = metadata.GetSettings<ModelAssetSettings>();

            return ParseModel(*file, [&directory](const fs::path& relative)
            {
                return AssetRegistry::ReadFile((directory / relative).lexically_normal());
            }, settings != nullptr ? settings->ImportScale : 1.0f);
        }

        UUID FindModelTexture(const AssetMetadata& model, const ModelData& data, const usize index)
        {
            AssetMetadata target;
            if (const auto* settings = model.GetSettings<ModelAssetSettings>())
            {
                if (const auto it = settings->ExtractedTextures.find(static_cast<u32>(index));
                    it != settings->ExtractedTextures.end() && AssetRegistry::TryGetMetadata(it->second, target))
                    return it->second;
            }

            const ModelImageData& image = data.Images[index];
            if (!image.Uri.empty())
                return AssetRegistry::GetHandle((model.Path.parent_path() / PathFromUtf8(image.Uri)).lexically_normal());

            const UUID embedded = GetModelTextureId(model.Handle, index);
            return AssetRegistry::TryGetMetadata(embedded, target) ? embedded : UUID{ 0 };
        }

        void ConfigureModelTextures(const AssetMetadata& metadata, const ModelData& model)
        {
            const auto* stored = metadata.GetSettings<ModelAssetSettings>();
            if (AssetRegistry::IsPacked() || stored == nullptr || stored->TexturesConfigured)
                return;

            bool complete = true;
            for (const ModelImageData& image : model.Images)
            {
                if (image.Uri.empty() || image.Usage == ModelImageUsage::Color) continue;

                const UUID texture = AssetRegistry::GetHandle(
                    (metadata.Path.parent_path() / PathFromUtf8(image.Uri)).lexically_normal());
                AssetMetadata textureMetadata;
                if (!texture.IsSet() || !AssetRegistry::TryGetMetadata(texture, textureMetadata))
                {
                    complete = false;
                    continue;
                }

                const auto* current = textureMetadata.GetSettings<TextureAssetSettings>();
                if (current == nullptr) continue;

                const bool normal = image.Usage == ModelImageUsage::Normal;
                TextureAssetSettings settings = *current;
                if (normal && settings.Type != TextureType::NormalMap)
                    settings.Type = TextureType::NormalMap;
                else if (!normal && settings.Type == TextureType::Default &&
                         settings.Sampling.Format != ImageFormat::RGBA8_UNORM)
                    settings.Sampling.Format = ImageFormat::RGBA8_UNORM;
                else
                    continue;

                AssetRegistry::SetSettings(texture, std::move(settings));
                AssetManager::Reload(texture);
                CORE_INFO("Model '{}': '{}' is used as {}, its texture settings were set up for that",
                          ToGenericUtf8(metadata.Path), image.Uri, normal ? "a normal map" : "a linear data map");
            }

            if (!complete) return;

            ModelAssetSettings settings = *stored;
            settings.TexturesConfigured = true;
            AssetRegistry::SetSettings(metadata.Handle, std::move(settings));
        }
    }

    MaterialData BuildModelMaterial(const AssetMetadata& model, const ModelData& data,
                                    const usize index, const bool report)
    {
        const ModelMaterialData& material = data.Materials[index];
        MaterialData result = material.Data;

        if (report)
        {
            for (const std::string& warning : material.Warnings)
                CORE_WARN("Model '{}', material '{}': {}", ToGenericUtf8(model.Path), material.Name, warning);
        }

        for (const ModelTextureSlot& slot : material.Textures)
        {
            if (const UUID texture = FindModelTexture(model, data, slot.Image); texture.IsSet())
            {
                result.Parameters[slot.Parameter] = MaterialTexture{ .Handle = texture };
                continue;
            }

            if (!report) continue;

            const ModelImageData& image = data.Images[slot.Image];
            if (image.Uri.empty())
            {
                CORE_WARN("Model '{}', material '{}': embedded image '{}' is neither PNG nor JPEG",
                          ToGenericUtf8(model.Path), material.Name, image.Name);
            } else
            {
                CORE_WARN("Model '{}', material '{}': image '{}' is not in the project",
                          ToGenericUtf8(model.Path), material.Name, image.Uri);
            }
        }

        return result;
    }

    MaterialData DocumentAssetTraits<MaterialAsset>::ReadSubAsset(const AssetMetadata& metadata)
    {
        AssetMetadata owner;
        if (AssetRegistry::TryGetMetadata(metadata.Parent, owner))
        {
            const Ref<const ModelData> model = AssetStores::Models().Load(metadata.Parent);
            for (usize i = 0; i < model->Materials.size(); ++i)
            {
                if (GetModelMaterialId(metadata.Parent, i) == metadata.Handle)
                    return BuildModelMaterial(owner, *model, i, true);
            }
        }

        CORE_ERROR("AssetManager: material '{}' is no longer part of its model", metadata.GetDisplayName());
        return MaterialData{ .Shader = MeshStandardShaderId };
    }

    Ref<const ModelData> ModelStore::Load(const UUID handle)
    {
        if (const auto it = m_Models.find(handle); it != m_Models.end())
            return it->second;

        if (const auto it = m_Pending.find(handle); it != m_Pending.end())
        {
            PendingModel pending = std::move(it->second);
            m_Pending.erase(it);
            return Store(handle, pending.Metadata, pending.Data.get());
        }

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Model)
        {
            CORE_WARN("AssetManager: model {} is missing", static_cast<u64>(handle));

            auto empty = MakeRef<const ModelData>();
            m_Models.emplace(handle, empty);
            return empty;
        }

        return Store(handle, metadata, ReadModel(metadata));
    }

    void ModelStore::Prefetch(const UUID handle)
    {
        if (m_Models.contains(handle) || m_Pending.contains(handle)) return;

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Model) return;

        m_Pending.emplace(handle, PendingModel{
            .Metadata = metadata,
            .Data     = JobSystem::Submit([metadata] { return ReadModel(metadata); })
        });
    }

    Ref<Mesh> ModelStore::LoadMesh(const UUID handle)
    {
        if (const auto it = m_Meshes.find(handle); it != m_Meshes.end())
            return it->second;

        Ref<Mesh> mesh;
        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Mesh)
            CORE_WARN("AssetManager: mesh {} is missing", static_cast<u64>(handle));
        else
        {
            const Ref<const ModelData> model = Load(metadata.Parent);
            for (usize i = 0; i < model->Meshes.size(); ++i)
            {
                if (GetModelMeshId(metadata.Parent, i) != handle) continue;

                const ModelMeshData& data = model->Meshes[i];
                if (data.Indices.empty())
                    CORE_WARN("AssetManager: mesh '{}' has no triangles", data.Name);
                else
                    mesh = CreateMesh(data.Vertices, data.Indices, data.Submeshes);
                break;
            }
        }

        m_Meshes.emplace(handle, mesh);
        return mesh;
    }

    Ref<const ModelMeshData> ModelStore::LoadMeshData(const UUID handle)
    {
        AssetMetadata metadata;
        if (!handle.IsSet() || !AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Mesh)
            return nullptr;

        const Ref<const ModelData> model = Load(metadata.Parent);
        for (usize i = 0; i < model->Meshes.size(); ++i)
        {
            if (GetModelMeshId(metadata.Parent, i) == handle)
                return Ref<const ModelMeshData>(model, &model->Meshes[i]);
        }
        return nullptr;
    }

    std::span<const UUID> ModelStore::GetMeshMaterials(const UUID mesh)
    {
        if (m_MeshMaterialsRevision != AssetRegistry::GetRevision())
        {
            m_MeshMaterials.clear();
            m_MeshMaterialsRevision = AssetRegistry::GetRevision();
        }

        if (const auto it = m_MeshMaterials.find(mesh); it != m_MeshMaterials.end())
            return it->second;

        std::vector<UUID> materials;

        AssetMetadata metadata;
        AssetMetadata owner;
        if (AssetRegistry::TryGetMetadata(mesh, metadata) && metadata.Type == AssetType::Mesh && metadata.IsSubAsset() &&
            AssetRegistry::TryGetMetadata(metadata.Parent, owner))
        {
            const auto* settings = owner.GetSettings<ModelAssetSettings>();
            const Ref<const ModelData> model = Load(metadata.Parent);

            for (usize i = 0; i < model->Meshes.size(); ++i)
            {
                if (GetModelMeshId(metadata.Parent, i) != mesh) continue;

                for (const std::optional<usize>& index : model->Meshes[i].SubmeshMaterials)
                {
                    UUID material{ 0 };
                    if (index)
                    {
                        material = GetModelMaterialId(metadata.Parent, *index);

                        AssetMetadata target;
                        if (settings != nullptr)
                        {
                            if (const auto remap = settings->RemappedMaterials.find(static_cast<u32>(*index));
                                remap != settings->RemappedMaterials.end() &&
                                AssetRegistry::TryGetMetadata(remap->second, target) && target.Type == AssetType::Material)
                                material = remap->second;
                        }
                    }
                    materials.push_back(material);
                }
                break;
            }
        }

        return m_MeshMaterials.insert_or_assign(mesh, std::move(materials)).first->second;
    }

    bool ModelStore::Contains(const UUID handle) const
    {
        return m_Models.contains(handle) || m_Pending.contains(handle);
    }

    void ModelStore::Reload(const UUID handle, const AssetMetadata& metadata)
    {
        if (metadata.Type != AssetType::Model) return;

        m_Pending.erase(handle);
        m_Models.erase(handle);
        m_MeshMaterials.clear();

        for (const UUID child : AssetRegistry::GetSubAssets(handle))
        {
            m_Meshes.erase(child);

            AssetMetadata childMetadata;
            if (!AssetRegistry::TryGetMetadata(child, childMetadata)) continue;

            AssetStores::Documents<MaterialAsset>().Reload(child, childMetadata);
            AssetStores::Async<TextureAsset>().Reload(child, childMetadata);
        }
    }

    void ModelStore::Update()
    {
        for (auto it = m_Pending.begin(); it != m_Pending.end();)
        {
            if (it->second.Data.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            {
                ++it;
                continue;
            }

            const UUID handle = it->first;
            PendingModel pending = std::move(it->second);
            it = m_Pending.erase(it);
            Store(handle, pending.Metadata, pending.Data.get());
        }
    }

    void ModelStore::Clear()
    {
        m_Pending.clear();
        m_Models.clear();
        m_Meshes.clear();
        m_MeshMaterials.clear();
    }

    Ref<const ModelData> ModelStore::Store(const UUID handle, const AssetMetadata& metadata, Result<ModelData> parsed)
    {
        ModelData data;
        if (parsed)
        {
            data = std::move(*parsed);
            ConfigureModelTextures(metadata, data);
        } else
            CORE_ERROR("AssetManager: cannot load '{}': {}", ToGenericUtf8(metadata.Path), parsed.error());

        auto model = MakeRef<const ModelData>(std::move(data));
        m_Models.insert_or_assign(handle, model);
        return model;
    }
}
