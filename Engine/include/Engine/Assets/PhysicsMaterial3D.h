#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"

#include <nlohmann/json_fwd.hpp>

namespace ByteForge
{
    inline constexpr const char* PhysicsMaterial3DExtension = ".bfphysmat3d";

    enum class PhysicsCombine : u8
    {
        Average,
        Minimum,
        Multiply,
        Maximum
    };

    struct PhysicsMaterial3D
    {
        f32 Friction = 0.6f;
        f32 Bounciness = 0.0f;
        PhysicsCombine FrictionCombine = PhysicsCombine::Average;
        PhysicsCombine BounceCombine = PhysicsCombine::Average;

        bool operator==(const PhysicsMaterial3D&) const = default;
    };

    class BYTEFORGE_API PhysicsMaterial3DAsset
    {
    public:
        using DataType = PhysicsMaterial3D;

        PhysicsMaterial3DAsset(const UUID handle, const PhysicsMaterial3D& material)
            : m_Handle(handle), m_Data(material) {}

        [[nodiscard]] UUID GetHandle() const { return m_Handle; }
        [[nodiscard]] bool IsFileBacked() const { return m_Handle.IsSet(); }

        [[nodiscard]] const PhysicsMaterial3D& GetData() const { return m_Data; }

    private:
        void SetData(const PhysicsMaterial3D& material) { m_Data = material; }

    private:
        template<typename> friend class DocumentStore;

        UUID m_Handle;
        PhysicsMaterial3D m_Data;
    };

    [[nodiscard]] BYTEFORGE_API Result<PhysicsMaterial3D> ParsePhysicsMaterial3D(const nlohmann::json& json);
    [[nodiscard]] BYTEFORGE_API nlohmann::json SerializePhysicsMaterial3D(const PhysicsMaterial3D& material);
}
