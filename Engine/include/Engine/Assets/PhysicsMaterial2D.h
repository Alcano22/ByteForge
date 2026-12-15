#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>

namespace ByteForge
{
    inline constexpr const char* PhysicsMaterial2DExtension = ".bfphysmat2d";

    struct PhysicsMaterial2D
    {
        f32 Friction = 0.6f;
        f32 Bounciness = 0.0f;

        bool operator==(const PhysicsMaterial2D&) const = default;
    };

    class BYTEFORGE_API PhysicsMaterial2DAsset
    {
    public:
        using DataType = PhysicsMaterial2D;

        PhysicsMaterial2DAsset(const UUID handle, const PhysicsMaterial2D& material)
            : m_Handle(handle), m_Data(material) {}

        [[nodiscard]] UUID GetHandle() const { return m_Handle; }
        [[nodiscard]] bool IsFileBacked() const { return m_Handle.IsSet(); }

        [[nodiscard]] const PhysicsMaterial2D& GetData() const { return m_Data; }

    private:
        void SetData(const PhysicsMaterial2D& material) { m_Data = material; }

    private:
        template<typename> friend class DocumentStore;

        UUID m_Handle;
        PhysicsMaterial2D m_Data;
    };

    [[nodiscard]] BYTEFORGE_API Result<PhysicsMaterial2D> ParsePhysicsMaterial2D(const nlohmann::json& json);
    [[nodiscard]] BYTEFORGE_API nlohmann::json SerializePhysicsMaterial2D(const PhysicsMaterial2D& material);
}
