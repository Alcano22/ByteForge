#pragma once

#include <Engine/Assets/AssetMetadata.h>
#include <Engine/Assets/MaterialAsset.h>
#include <Engine/Renderer/MeshPrimitives.h>
#include <Engine/Renderer/PerspectiveCamera.h>
#include <Engine/Scene/Scene.h>

#include <glm/glm.hpp>

#include <optional>
#include <vector>

namespace ByteForge
{
    class PreviewScene
    {
    public:
        struct Stats
        {
            usize Meshes = 0;
            usize Submeshes = 0;
            u64 Vertices = 0;
            u64 Triangles = 0;
            usize Materials = 0;
            glm::vec3 Size{ 0.0f };
        };

        [[nodiscard]] static bool Supports(AssetType type);

        [[nodiscard]] static std::optional<UUID> FindModel(const AssetMetadata& metadata);

        [[nodiscard]] static Result<Scope<PreviewScene>> Create(const AssetMetadata& metadata,
                                                                PrimitiveShape materialShape = PrimitiveShape::Sphere);

        [[nodiscard]] Scene& GetScene() { return m_Scene; }
        [[nodiscard]] const Stats& GetStats() const { return m_Stats; }
        [[nodiscard]] bool IsEmpty() const { return m_Stats.Meshes == 0; }

        [[nodiscard]] bool IsReady() const;

        void PlaceCamera(PerspectiveCamera& camera, f32 yaw, f32 pitch, f32 zoom, f32 aspect) const;

    private:
        PreviewScene() = default;

        [[nodiscard]] Result<void> Fill(const AssetMetadata& metadata, PrimitiveShape materialShape);
        void AddStudioLight();
        void Measure();

    public:
        static constexpr f32 FieldOfView  = 0.6981317f; // 40 degrees
        static constexpr f32 DefaultYaw   = 0.6108652f; // 35 degrees
        static constexpr f32 DefaultPitch = 0.3490659f; // 20 degrees

    private:
        Scene m_Scene;
        Stats m_Stats;
        glm::vec3 m_Center{ 0.0f };
        f32 m_Radius = 1.0f;
        std::vector<Ref<MaterialAsset>> m_Materials;
    };
}
