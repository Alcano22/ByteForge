#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/ImageFormat.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Tonemapping.h"

#include <glm/glm.hpp>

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
        static constexpr ImageFormat SceneColorFormat = ImageFormat::RGBA16F;
        static constexpr ImageFormat SceneDepthFormat = ImageFormat::Depth32F;
        static constexpr ImageFormat EntityIdFormat   = ImageFormat::R32_UINT;

        explicit TonemapRenderer(const TonemapRendererSpec& spec = {});

        void Resize(glm::uvec2 size);
        void Draw(const TonemapSettings& settings) const;

        void Prepare(const TonemapSettings& settings) const;

        [[nodiscard]] const Ref<RenderTarget>& GetSceneTarget() const;

        [[nodiscard]] ImageFormat GetSceneEntityIdFormat() const
        {
            return m_Spec.EntityIds ? EntityIdFormat : ImageFormat::None;
        }

    private:
        TonemapRendererSpec m_Spec;
        Ref<Material> m_Material;
        Ref<Mesh> m_FullscreenTriangle;
        Ref<RenderTarget> m_SceneTarget;
        Ref<Material> m_LdrMaterial;
        Ref<Material> m_FxaaMaterial;
        Ref<RenderTarget> m_LdrTarget;
    };
}
