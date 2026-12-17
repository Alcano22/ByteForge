#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/MeshRenderer.h"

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

        Ref<StorageTexture> m_BrdfLut;
        Ref<ComputeKernel> m_BrdfKernel;
        bool m_BrdfLutReady = false;
    };
}
