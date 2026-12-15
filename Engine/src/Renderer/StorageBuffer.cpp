#include "Engine/Renderer/StorageBuffer.h"
#include "Renderer/RenderBackend.h"

namespace ByteForge
{
    Ref<StorageBuffer> StorageBuffer::Create(const u64 size)
    {
        return RenderBackend::Get().CreateStorageBuffer(size);
    }
}
