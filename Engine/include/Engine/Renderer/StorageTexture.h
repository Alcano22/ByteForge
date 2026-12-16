#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/ImageFormat.h"
#include "Engine/Renderer/Texture2D.h"

#include <cstddef>
#include <vector>

namespace ByteForge
{
    struct StorageTextureSpec
    {
        u32 Width = 0;
        u32 Height = 0;
        ImageFormat Format = ImageFormat::RGBA16F;
        TextureFilter Filter = TextureFilter::Linear;
        TextureWrap Wrap = TextureWrap::ClampToEdge;
    };

    class BYTEFORGE_API StorageTexture : public Texture2D
    {
    public:
        [[nodiscard]] virtual ImageFormat GetFormat() const = 0;
        [[nodiscard]] virtual std::vector<std::byte> ReadPixels() const = 0;

        [[nodiscard]] static Ref<StorageTexture> Create(const StorageTextureSpec& spec);
    };
}
