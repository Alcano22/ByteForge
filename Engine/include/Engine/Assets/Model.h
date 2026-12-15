#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Assets/MaterialAsset.h"
#include "Engine/Assets/SpriteSheet.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Submesh.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ByteForge
{
    class Entity;
    class Scene;

    struct ModelAssetSettings
    {
        f32 ImportScale = 1.0f;
        std::map<u32, UUID> RemappedMaterials;
        std::map<u32, UUID> ExtractedTextures;
        bool TexturesConfigured = false;
    };

    struct ModelMeshData
    {
        std::string Name;
        std::vector<MeshVertex> Vertices;
        std::vector<u32> Indices;
        std::vector<Submesh> Submeshes;
        std::vector<std::optional<usize>> SubmeshMaterials;
    };

    enum class ModelImageUsage : u8
    {
        Color,
        Linear,
        Normal
    };

    struct ModelImageData
    {
        std::string Name;
        std::string Uri;
        std::string Extension;
        ModelImageUsage Usage = ModelImageUsage::Color;
    };

    struct ModelTextureSlot
    {
        std::string Parameter;
        usize Image = 0;

        bool operator==(const ModelTextureSlot&) const = default;
    };

    struct ModelMaterialData
    {
        std::string Name;
        MaterialData Data;
        std::vector<ModelTextureSlot> Textures;
        std::vector<std::string> Warnings;
    };

    struct ModelNode
    {
        std::string Name;
        std::optional<usize> Parent;

        glm::vec3 Position{ 0.0f };
        glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
        glm::vec3 Scale{ 1.0f };

        std::optional<usize> MeshIndex;
    };

    struct ModelData
    {
        std::vector<ModelMeshData> Meshes;
        std::vector<ModelNode> Nodes;
        std::vector<ModelMaterialData> Materials;
        std::vector<ModelImageData> Images;
    };

    struct ModelInfo
    {
        std::vector<std::string> MeshNames;
        std::vector<ModelMaterialData> Materials;
        std::vector<ModelImageData> Images;
    };

    using ModelFileReader = std::function<Result<std::vector<std::byte>>(const fs::path& relativePath)>;

    [[nodiscard]] BYTEFORGE_API Result<ModelData> ParseModel(std::span<const std::byte> file,
                                                             const ModelFileReader& readFile,
                                                             f32 importScale = 1.0f);

    [[nodiscard]] BYTEFORGE_API Result<ModelInfo> ReadModelInfo(std::span<const std::byte> file);

    [[nodiscard]] BYTEFORGE_API UUID GetModelMeshId(UUID model, usize meshIndex);
    [[nodiscard]] BYTEFORGE_API UUID GetModelMaterialId(UUID model, usize materialIndex);
    [[nodiscard]] BYTEFORGE_API UUID GetModelTextureId(UUID model, usize imageIndex);

    [[nodiscard]] BYTEFORGE_API Result<std::vector<std::byte>> ReadModelImage(std::span<const std::byte> file,
                                                                              const ModelFileReader& readFile,
                                                                              usize imageIndex);

    [[nodiscard]] BYTEFORGE_API TextureAssetSettings GetModelTextureSettings(ModelImageUsage usage);

    BYTEFORGE_API Entity CreateModelEntities(Scene& scene, UUID model, const ModelData& data, const std::string& name);
}
