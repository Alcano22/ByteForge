#pragma once

#include "Assets/AssetStore.h"

#include "Engine/Assets/AssetMetadata.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Assets/Model.h"
#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"

#include <future>
#include <span>
#include <unordered_map>
#include <vector>

namespace ByteForge
{
    class Mesh;

    class ModelStore final : public AssetStore
    {
    public:
        [[nodiscard]] Ref<const ModelData> Load(UUID handle);
        void Prefetch(UUID handle);
        [[nodiscard]] bool IsLoaded(const UUID handle) const { return m_Models.contains(handle); }

        [[nodiscard]] Ref<Mesh> LoadMesh(UUID handle);
        [[nodiscard]] Ref<const ModelMeshData> LoadMeshData(UUID handle);

        [[nodiscard]] std::span<const UUID> GetMeshMaterials(UUID mesh);

        void InvalidateMeshMaterials() { m_MeshMaterials.clear(); }

        [[nodiscard]] bool Contains(UUID handle) const override;
        void Reload(UUID handle, const AssetMetadata& metadata) override;
        void Update() override;
        void Clear() override;

    private:
        Ref<const ModelData> Store(UUID handle, const AssetMetadata& metadata, Result<ModelData> parsed);

    private:
        struct PendingModel
        {
            AssetMetadata Metadata;
            std::future<Result<ModelData>> Data;
        };

        std::unordered_map<UUID, Ref<const ModelData>> m_Models;
        std::unordered_map<UUID, PendingModel> m_Pending;
        std::unordered_map<UUID, Ref<Mesh>> m_Meshes;
        std::unordered_map<UUID, std::vector<UUID>> m_MeshMaterials;
        u64 m_MeshMaterialsRevision = 0;
    };

    [[nodiscard]] MaterialData BuildModelMaterial(const AssetMetadata& model, const ModelData& data,
                                                  usize index, bool report);
}
