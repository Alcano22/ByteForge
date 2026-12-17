#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/Environment.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Texture2D.h"
#include "Renderer/Mesh/DepthPrepass.h"

#include <array>
#include <limits>

namespace ByteForge
{
    class AmbientOcclusionPass : NonCopyable
    {
    public:
        explicit AmbientOcclusionPass(Ref<Mesh> fullscreenTriangle);

        void EnsureTargets(const RenderTarget& prepass, bool prepassResized, bool halfResolution);

        void Render(const PrepassCamera& camera, const AmbientOcclusionSettings& settings);

        [[nodiscard]] bool IsReady(const u64 frame) const { return m_Frame == frame && m_Result != nullptr; }
        [[nodiscard]] const Ref<Texture2D>& GetResult() const { return m_Result; }

    private:
        Ref<Mesh> m_FullscreenTriangle;

        Ref<Material> m_Material;
        Ref<Material> m_FilterMaterial;
        std::array<Ref<Material>, 2> m_TemporalMaterials;
        std::array<Ref<Material>, 2> m_UpsampleMaterials;

        Ref<RenderTarget> m_Raw;
        Ref<RenderTarget> m_Filtered;
        std::array<Ref<RenderTarget>, 2> m_History;
        Ref<RenderTarget> m_Full;
        Ref<Texture2D> m_Result;

        u32 m_HistoryIndex = 0;
        bool m_HistoryValid = false;
        bool m_HalfResolution = false;
        u64 m_Frame = std::numeric_limits<u64>::max();
    };
}
