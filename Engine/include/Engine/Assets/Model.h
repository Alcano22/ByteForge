#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"
#include "Engine/Renderer/MeshVertex.h"
#include "Engine/Renderer/Submesh.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <functional>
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
    };

    struct ModelMeshData
    {
        std::string Name;
        std::vector<MeshVertex> Vertices;
        std::vector<u32> Indices;
        std::vector<Submesh> Submeshes;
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
    };

    using ModelFileReader = std::function<Result<std::vector<std::byte>>(const fs::path& relativePath)>;

    [[nodiscard]] BYTEFORGE_API Result<ModelData> ParseModel(std::span<const std::byte> file,
                                                             const ModelFileReader& readFile,
                                                             f32 importScale = 1.0f);

    [[nodiscard]] BYTEFORGE_API Result<std::vector<std::string>> ReadModelMeshNames(std::span<const std::byte> file);

    [[nodiscard]] BYTEFORGE_API UUID GetModelMeshId(UUID model, usize meshIndex);

    BYTEFORGE_API Entity CreateModelEntities(Scene& scene, UUID model, const ModelData& data, const std::string& name);
}
