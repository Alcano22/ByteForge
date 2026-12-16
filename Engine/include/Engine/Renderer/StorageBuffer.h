#pragma once

#include "Engine/Core/Core.h"

#include <cstddef>
#include <span>
#include <type_traits>
#include <vector>

namespace ByteForge
{
    class BYTEFORGE_API StorageBuffer
    {
    public:
        virtual ~StorageBuffer() = default;

        virtual void SetDataRaw(std::span<const std::byte> data, u64 offset = 0) = 0;

        template<typename T, usize Extent>
        void SetData(const std::span<T, Extent> elements, const u64 firstElement = 0)
        {
            static_assert(std::is_trivially_copyable_v<T>, "Storage buffer data must be trivially copyable");
            SetDataRaw(std::as_bytes(elements), firstElement * sizeof(T));
        }

        [[nodiscard]] virtual u64 GetSize() const = 0;
        [[nodiscard]] virtual std::vector<std::byte> ReadData() const = 0;

        [[nodiscard]] static Ref<StorageBuffer> Create(u64 size);
    };
}
