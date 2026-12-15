#include "Engine/Renderer/StorageTexture.h"
#include "Renderer/RenderBackend.h"

namespace ByteForge
{
    Ref<StorageTexture> StorageTexture::Create(const StorageTextureSpec& spec)
    {
        return RenderBackend::Get().CreateStorageTexture(spec);
    }
}
