#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Assets/TextureAsset.h"
#include "Engine/Renderer/Environment.h"
#include "Engine/Renderer/Texture2D.h"
#include "Engine/Scene/UUID.h"

#include <glm/glm.hpp>

#include <utility>

namespace ByteForge
{
    inline constexpr const char* EnvironmentMapExtension = ".hdr";

    inline constexpr u32 MinEnvironmentMapWidth = 256;
    inline constexpr u32 MaxEnvironmentMapWidth = 8192;

    inline constexpr u32 EnvironmentProbeWidth = 128;

    struct EnvironmentMapSettings
    {
        u32 MaxWidth = 2048;

        bool operator==(const EnvironmentMapSettings&) const = default;
    };

    class EnvironmentMapAsset
    {
    public:
        EnvironmentMapAsset(const UUID handle, Ref<Texture2D> placeholder)
            : m_Handle(handle), m_Texture(std::move(placeholder)) {}

        [[nodiscard]] UUID GetHandle() const { return m_Handle; }
        [[nodiscard]] const Ref<Texture2D>& GetTexture() const { return m_Texture; }
        [[nodiscard]] AssetLoadState GetState() const { return m_State; }
        [[nodiscard]] u64 GetRevision() const { return m_Revision; }

        [[nodiscard]] const EnvironmentImage& GetProbe() const { return m_Probe; }
        [[nodiscard]] glm::uvec2 GetSourceSize() const { return m_SourceSize; }

    private:
        template<typename> friend class AsyncStore;
        template<typename> friend struct AsyncAssetTraits;

        UUID m_Handle;
        Ref<Texture2D> m_Texture;
        AssetLoadState m_State = AssetLoadState::Loading;
        u64 m_Revision = 0;

        EnvironmentImage m_Probe;
        glm::uvec2 m_SourceSize{ 0 };
    };
}
