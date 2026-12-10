#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Texture2D.h"

#include <glm/glm.hpp>

namespace ByteForge
{
    struct TexturePreviewView
    {
        glm::vec2 ViewMin{ 0.0f };
        glm::vec2 ViewMax{ 1.0f };
        glm::vec2 RegionMin{ 0.0f };
        glm::vec2 RegionMax{ 1.0f };

        glm::bvec4 Channels{ true };

        f32 Lod = 0.0f;
        bool ExactTexels = false;
        u32 Mip = 0;

        bool RawData = false;
    };

    class BYTEFORGE_API TexturePreviewRenderer : NonCopyable
    {
    public:
        TexturePreviewRenderer();

        void Render(const Ref<Texture2D>& texture, glm::uvec2 size, const TexturePreviewView& view);

        [[nodiscard]] const Ref<RenderTarget>& GetTarget() const { return m_Target; }

    private:
        void EnsureTarget(glm::uvec2 size);

    private:
        Ref<Material> m_Material;
        Ref<Mesh> m_FullscreenTriangle;
        Ref<RenderTarget> m_Target;
        Ref<Texture2D> m_Texture;
    };
}
