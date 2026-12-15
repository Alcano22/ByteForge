#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Renderer/Pipeline.h"
#include "Engine/Renderer/Texture2D.h"
#include "Engine/Renderer/TextureCube.h"
#include "Engine/Renderer/TextureArray.h"
#include "Engine/Renderer/StorageBuffer.h"
#include "Engine/Renderer/StorageTexture.h"

#include <cstddef>
#include <span>
#include <string_view>
#include <type_traits>

namespace ByteForge
{
    class BYTEFORGE_API Material
    {
    public:
        virtual ~Material() = default;

        [[nodiscard]] virtual const Ref<Pipeline>& GetPipeline() const = 0;

        virtual void SetRaw(std::string_view name, std::span<const std::byte> data) = 0;

        virtual void SetTexture(std::string_view name, const Ref<Texture>& texture) = 0;

        virtual void SetStorageBuffer(std::string_view name, const Ref<StorageBuffer>& buffer) = 0;

        virtual void SetStorageTexture(std::string_view name, const Ref<StorageTexture>& texture) = 0;

        void Set(const std::string_view name, const Ref<Texture2D>& texture) { SetTexture(name, texture); }
        void Set(const std::string_view name, const Ref<TextureCube>& texture) { SetTexture(name, texture); }
        void Set(const std::string_view name, const Ref<TextureArray>& texture) { SetTexture(name, texture); }
        void Set(const std::string_view name, const Ref<StorageBuffer>& buffer) { SetStorageBuffer(name, buffer); }
        void Set(const std::string_view name, const Ref<StorageTexture>& texture) { SetStorageTexture(name, texture); }

        template<typename T>
        void Set(const std::string_view name, const T& value)
        {
            static_assert(std::is_trivially_copyable_v<T>, "Material parameters must be trivially copyable");
            SetRaw(name, std::as_bytes(std::span(&value, 1)));
        }

        static Ref<Material> Create(const Ref<Pipeline>& pipeline);
    };
}
