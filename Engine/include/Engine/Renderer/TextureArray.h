#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/ImageFormat.h"
#include "Engine/Renderer/RenderTarget.h"
#include "Engine/Renderer/Texture.h"
#include "Engine/Renderer/Texture2D.h"

#include <memory>

namespace ByteForge
{
    struct TextureArraySpec
    {
        u32 Width = 1024;
        u32 Height = 1024;
        u32 Layers = 1;
        ImageFormat Format = ImageFormat::Depth32F;
        TextureFilter Filter = TextureFilter::Linear;
        bool CompareDepth = false;
    };

    class BYTEFORGE_API TextureArray : public Texture, public std::enable_shared_from_this<TextureArray>
    {
    public:
        [[nodiscard]] virtual u32 GetWidth() const = 0;
        [[nodiscard]] virtual u32 GetHeight() const = 0;
        [[nodiscard]] virtual u32 GetLayerCount() const = 0;
        [[nodiscard]] virtual ImageFormat GetFormat() const = 0;

        [[nodiscard]] virtual Ref<RenderTarget> GetLayerTarget(u32 layer) = 0;

        static Ref<TextureArray> Create(const TextureArraySpec& spec);
    };
}
