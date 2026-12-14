#include "Engine/Renderer/ImageEncoder.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace ByteForge
{
    Result<std::vector<std::byte> > EncodePng(const u32 width, const u32 height, const std::span<const std::byte> rgba)
    {
        const usize expected = static_cast<usize>(width) * height * 4;
        if (width == 0 || height == 0 || rgba.size() != expected)
            return Unexpected("EncodePng: expected {} bytes of RGBA pixels, got {}", expected, rgba.size());

        std::vector<std::byte> encoded;

        const auto append = [](void* context, void* data, const int size)
        {
            auto& out = *static_cast<std::vector<std::byte>*>(context);
            const auto* bytes = static_cast<const std::byte*>(data);
            out.insert(out.end(), bytes, bytes + size);
        };

        if (stbi_write_png_to_func(append, &encoded, static_cast<int>(width), static_cast<int>(height), 4,
                                   rgba.data(), static_cast<int>(width * 4)) == 0)
            return Unexpected("EncodePng: stb could not write the image");

        return encoded;
    }
}
