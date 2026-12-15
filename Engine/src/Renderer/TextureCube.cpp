#include "Engine/Renderer/TextureCube.h"
#include "Renderer/RenderBackend.h"

namespace ByteForge
{
    Ref<TextureCube> TextureCube::Create(const TextureCubeSpec& spec)
    {
        return RenderBackend::Get().CreateTextureCube(spec);
    }
}
