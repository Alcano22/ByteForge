#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/MeshRenderer.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/TonemapRenderer.h"

#include <cstddef>
#include <functional>
#include <vector>

namespace ByteForge
{
    class BYTEFORGE_API ThumbnailRenderer : NonCopyable
    {
    public:
        using MeshCallback = std::function<void(MeshRenderer&)>;

        explicit ThumbnailRenderer(u32 size);

        void Render(const MeshCallback& prepare, const MeshCallback& draw);

        [[nodiscard]] std::vector<std::byte> ReadPixels() const;

        [[nodiscard]] u32 GetSize() const { return m_Size; }

    private:
        u32 m_Size;
        Scope<TonemapRenderer> m_Tonemap;
        Scope<MeshRenderer> m_Meshes;
        Ref<RenderTarget> m_Tonemapped;
        Ref<RenderTarget> m_Output;
        Ref<Material> m_Compose;
        Ref<Mesh> m_FullscreenTriangle;
    };
}
