#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/NonCopyable.h"
#include "Engine/Renderer/Material.h"
#include "Engine/Renderer/Mesh.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Texture2D.h"

#include <array>

namespace ByteForge
{
    class SceneColorPyramid : NonCopyable
    {
    public:
        explicit SceneColorPyramid(Ref<Mesh> fullscreenTriangle);

        void SetSource(const Ref<RenderTarget>& source);
        [[nodiscard]] bool HasSource() const { return m_Source != nullptr; }

        void Capture();

        [[nodiscard]] const Ref<Texture2D>& GetLevel(const usize level) const { return m_Textures[level]; }

    public:
        static constexpr usize LevelCount = 3;

    private:
        Ref<Mesh> m_FullscreenTriangle;
        Ref<RenderTarget> m_Source;

        std::array<Ref<RenderTarget>, LevelCount> m_Levels;
        std::array<Ref<Texture2D>, LevelCount> m_Textures;

        Ref<Material> m_CopyMaterial;
        std::array<Ref<Material>, LevelCount - 1> m_DownsampleMaterials;
    };
}
