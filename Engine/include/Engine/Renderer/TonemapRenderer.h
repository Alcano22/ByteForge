#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/ImageFormat.h"
#include "Engine/Renderer/Texture2D.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Tonemapping.h"

#include <glm/glm.hpp>

#include <array>

namespace ByteForge
{
    struct TonemapRendererSpec
    {
        ImageFormat ColorFormat = ImageFormat::Swapchain;
        ImageFormat DepthFormat = ImageFormat::Depth32F;

        bool EntityIds = false;
    };

    class BYTEFORGE_API TonemapRenderer : NonCopyable
    {
    public:
        static constexpr ImageFormat SceneColorFormat    = ImageFormat::RGBA16F;
        static constexpr ImageFormat SceneVelocityFormat = ImageFormat::RG16F;
        static constexpr ImageFormat SceneDepthFormat    = ImageFormat::Depth32F;
        static constexpr ImageFormat EntityIdFormat      = ImageFormat::R32_UINT;

        explicit TonemapRenderer(const TonemapRendererSpec& spec = {});

        void Resize(glm::uvec2 size);

        void Prepare(const TonemapSettings& settings);
        void Draw(const TonemapSettings& settings) const;

        void SetMotionVectorDebug(const bool enabled) { m_ShowMotion = enabled; }

        void SetLensDirt(const Ref<Texture2D>& texture);

        [[nodiscard]] const Ref<RenderTarget>& GetSceneTarget() const;

        [[nodiscard]] ImageFormat GetSceneEntityIdFormat() const
        {
            return m_Spec.EntityIds ? EntityIdFormat : ImageFormat::None;
        }

    private:
        void RenderBloom(const BloomSettings& bloom, usize source);

    private:
        TonemapRendererSpec m_Spec;
        Ref<Material> m_Material;
        Ref<Mesh> m_FullscreenTriangle;
        Ref<RenderTarget> m_SceneTarget;
        Ref<Material> m_LdrMaterial;
        Ref<Material> m_FxaaMaterial;
        Ref<RenderTarget> m_LdrTarget;

        std::array<Ref<RenderTarget>, 2> m_History;
        std::array<Ref<Material>, 2> m_ResolveMaterials;
        std::array<Ref<Material>, 2> m_ResolvedLdrMaterials;
        Ref<Material> m_SharpenMaterial;
        Ref<Material> m_MotionMaterial;
        u32 m_HistoryIndex = 0;
        bool m_HistoryValid = false;
        bool m_ShowMotion = false;

        Ref<Pipeline> m_BloomFirstPipeline;
        Ref<Pipeline> m_BloomDownPipeline;
        Ref<Pipeline> m_BloomUpPipeline;
        std::array<Ref<Material>, 3> m_BloomFirstMaterials;
        std::vector<Ref<RenderTarget>> m_BloomDown;
        std::vector<Ref<RenderTarget>> m_BloomUp;
        std::vector<Ref<Material>> m_BloomDownMaterials;
        std::vector<Ref<Material>> m_BloomUpMaterials;
        bool m_BloomCleared = false;

        Ref<Texture2D> m_BlackTexture;
        Ref<Texture2D> m_LensDirt;
    };
}
