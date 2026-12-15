#include "Engine/Renderer/ImageDecoder.h"
#include "Engine/Core/Core.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <limits>

namespace ByteForge
{
    Result<DecodedImage> DecodeImage(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file)
            return Unexpected("cannot open '{}'", ToUtf8(path));

        const std::streamsize fileSize = file.tellg();
        if (fileSize <= 0)
            return Unexpected("'{}' is empty", ToUtf8(path));

        std::vector<std::byte> encoded(static_cast<usize>(fileSize));
        file.seekg(0, std::ios::beg);
        if (!file.read(reinterpret_cast<char*>(encoded.data()), fileSize))
            return Unexpected("cannot read '{}'", ToUtf8(path));

        return DecodeImage(encoded, ToUtf8(path));
    }

    Result<DecodedImage> DecodeImage(const std::span<const std::byte> encoded, const std::string_view name)
    {
        if (encoded.empty())
            return Unexpected("'{}' is empty", name);
        if (encoded.size() > static_cast<usize>(std::numeric_limits<i32>::max()))
            return Unexpected("'{}' is too large", name);

        i32 width = 0, height = 0, channels = 0;
        stbi_uc* decoded = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(encoded.data()),
                                                 static_cast<i32>(encoded.size()),
                                                 &width, &height, &channels, STBI_rgb_alpha);
        if (decoded == nullptr)
            return Unexpected("cannot decode '{}': {}", name, stbi_failure_reason());

        const Scope<stbi_uc, decltype(&stbi_image_free)> pixels(decoded, &stbi_image_free);

        const auto* bytes = reinterpret_cast<const std::byte*>(pixels.get());
        const usize byteCount = static_cast<usize>(width) * static_cast<usize>(height) * 4;

        return DecodedImage{
            .Width  = static_cast<u32>(width),
            .Height = static_cast<u32>(height),
            .Pixels = std::vector<std::byte>(bytes, bytes + byteCount)
        };
    }

    Result<EnvironmentImage> DecodeHdrImage(const std::span<const std::byte> encoded, const std::string_view name)
    {
        if (encoded.empty())
            return Unexpected("'{}' is empty", name);
        if (encoded.size() > static_cast<usize>(std::numeric_limits<i32>::max()))
            return Unexpected("'{}' is too large", name);

        const auto* bytes = reinterpret_cast<const stbi_uc*>(encoded.data());
        const auto size = static_cast<i32>(encoded.size());
        if (stbi_is_hdr_from_memory(bytes, size) == 0)
            return Unexpected("'{}' is not a Radiance HDR image", name);

        i32 width = 0, height = 0, channels = 0;
        f32* decoded = stbi_loadf_from_memory(bytes, size, &width, &height, &channels, STBI_rgb);
        if (decoded == nullptr)
            return Unexpected("cannot decode '{}': {}", name, stbi_failure_reason());

        const Scope<f32, decltype(&stbi_image_free)> pixels(decoded, &stbi_image_free);

        EnvironmentImage image{
            .Width  = static_cast<u32>(width),
            .Height = static_cast<u32>(height),
            .Pixels = std::vector<glm::vec3>(static_cast<usize>(width) * static_cast<usize>(height))
        };

        for (usize i = 0; i < image.Pixels.size(); ++i)
        {
            for (glm::length_t c = 0; c < 3; ++c)
            {
                const f32 value = pixels.get()[i * 3 + static_cast<usize>(c)];
                image.Pixels[i][c] = std::isfinite(value) ? std::max(value, 0.0f) : 0.0f;
            }
        }

        return image;
    }
}
