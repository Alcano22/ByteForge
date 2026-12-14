#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/ImageFormat.h"
#include "Engine/Renderer/Texture2D.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ByteForge
{
    enum class RenderTargetLoad : u8
    {
        Clear,
        Keep
    };

    struct RenderTargetSpec
    {
        u32 Width = 1280;
        u32 Height = 720;

        std::vector<ImageFormat> ColorFormats{ ImageFormat::RGBA8_SRGB };
        ImageFormat DepthFormat = ImageFormat::Depth32F;
        glm::vec4 ClearColor{ 0.01f, 0.01f, 0.01f, 1.0f };
    };

    class BYTEFORGE_API ColorReadback
    {
    public:
        virtual ~ColorReadback() = default;

        [[nodiscard]] virtual bool IsReady() const = 0;

        [[nodiscard]] virtual std::vector<std::byte> GetPixels() const = 0;
    };

    class BYTEFORGE_API RenderTarget
    {
    public:
        virtual ~RenderTarget() = default;

        [[nodiscard]] virtual u32 GetWidth() const = 0;
        [[nodiscard]] virtual u32 GetHeight() const = 0;

        [[nodiscard]] virtual u32 ReadPixel(u32 attachment, u32 x, u32 y) const = 0;
        [[nodiscard]] virtual Ref<ColorReadback> RequestReadColor(u32 attachment) const = 0;

        [[nodiscard]] virtual Ref<Texture2D> GetColorTexture(u32 attachment,
                                                             TextureFilter filter = TextureFilter::Nearest) const = 0;
        [[nodiscard]] virtual Ref<Texture2D> GetDepthTexture() const = 0;

        static Ref<RenderTarget> Create(const RenderTargetSpec& spec);
    };
}
