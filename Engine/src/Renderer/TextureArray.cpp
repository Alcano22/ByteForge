#include "Engine/Renderer/TextureArray.h"
#include "Renderer/RenderBackend.h"

namespace ByteForge
{
    Ref<TextureArray> TextureArray::Create(const TextureArraySpec& spec)
    {
        return RenderBackend::Get().CreateTextureArray(spec);
    }
}
