#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Assets/RenderPipeline.h"
#include "Engine/Renderer/ComputeKernel.h"
#include "Engine/Renderer/Environment.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/MeshRendererTypes.h"
#include "Engine/Renderer/SceneLighting.h"
#include "Engine/Renderer/StorageTexture.h"
#include "Engine/Renderer/Texture2D.h"
#include "Engine/Renderer/TextureCube.h"

#include <glm/glm.hpp>

#include <span>

namespace ByteForge
{
    class EnvironmentLighting : NonCopyable
    {
    public:
        EnvironmentLighting(const MeshRendererSpec& spec, bool linearizeColors,
                            Ref<Mesh> fullscreenTriangle, Ref<Texture2D> blackTexture);

        void Prepare(const EnvironmentSettings& environment);

        void SetReflections(const RenderPipelineReflections& reflections);

        [[nodiscard]] SceneEnvironment Update(const EnvironmentSettings& environment,
                                              std::span<const SceneDirectionalLight> directional);

        void DrawSkybox(const glm::mat4& inverseViewProjection);

        [[nodiscard]] const Ref<TextureCube>& GetSpecular() const { return m_Specular; }
        [[nodiscard]] const Ref<StorageTexture>& GetBrdfLut() const { return m_BrdfLut; }

    private:
        void EnsureBrdfLut();
        void Filter(const EnvironmentSettings& environment, const Ref<Texture2D>& map);

    private:
        bool m_LinearizeColors;
        Ref<Mesh> m_FullscreenTriangle;
        Ref<Texture2D> m_BlackTexture;

        EnvironmentSettings m_AmbientKey;
        u64 m_AmbientMapRevision = 0;
        SkyGradient m_Sky;
        AmbientSH m_AmbientSH{};
        bool m_AmbientReady = false;

        Ref<Material> m_Skybox;
        Ref<Texture2D> m_SkyboxTexture;
        Ref<Texture2D> m_SkyboxMap;
        glm::vec4 m_SkyboxMapParams{ 0.0f };

        Ref<TextureCube> m_Specular;
        Ref<Material> m_Prefilter;
        Ref<Texture2D> m_PrefilterSource;
        EnvironmentSettings m_FilteredEnvironment;
        u64 m_FilteredMapRevision = 0;
        bool m_SpecularReady = false;
        bool m_ReflectionsEnabled = true;

        Ref<StorageTexture> m_BrdfLut;
        Ref<ComputeKernel> m_BrdfKernel;
        bool m_BrdfLutReady = false;
    };
}
