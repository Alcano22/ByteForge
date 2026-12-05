#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/ImageFormat.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Texture.h"
#include "Engine/Renderer/Texture2D.h"

#include <memory>

namespace ByteForge
{
    inline constexpr u32 CubeFaceCount = 6;

    struct TextureCubeSpec
    {
        u32 Size = 256;
        ImageFormat Format = ImageFormat::RGBA16F;
        u32 MipLevels = 1;
        TextureFilter Filter = TextureFilter::Linear;
    };

    class BYTEFORGE_API TextureCube : public Texture, public std::enable_shared_from_this<TextureCube>
    {
    public:
        [[nodiscard]] virtual u32 GetSize() const = 0;
        [[nodiscard]] virtual u32 GetMipLevels() const = 0;
        [[nodiscard]] virtual ImageFormat GetFormat() const = 0;

        [[nodiscard]] virtual Ref<RenderTarget> GetFaceTarget(u32 face, u32 mipLevel) = 0;

        static Ref<TextureCube> Create(const TextureCubeSpec& spec);
    };
}
