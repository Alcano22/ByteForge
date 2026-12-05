#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Texture.h"
#include "Engine/Renderer/ImageFormat.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

namespace ByteForge
{
    enum class TextureFilter { Nearest, Linear };
    enum class TextureWrap { Repeat, ClampToEdge };

    struct TextureSettings
    {
        ImageFormat Format = ImageFormat::RGBA8_SRGB;
        TextureFilter Filter = TextureFilter::Linear;
        TextureWrap Wrap = TextureWrap::Repeat;
        bool GenerateMips = true;

        [[nodiscard]] bool operator==(const TextureSettings&) const = default;
    };

    class BYTEFORGE_API Texture2D : public Texture
    {
    public:
        ~Texture2D() override = default;

        [[nodiscard]] virtual u32 GetWidth() const = 0;
        [[nodiscard]] virtual u32 GetHeight() const = 0;
        [[nodiscard]] virtual u32 GetMipLevels() const = 0;
        [[nodiscard]] virtual TextureFilter GetFilter() const = 0;

        static Ref<Texture2D> Create(u32 width, u32 height, std::span<const std::byte> pixels,
                                     const TextureSettings& settings = {});

        static Ref<Texture2D> Load(const fs::path& path, const TextureSettings& settings = {});
    };
}
