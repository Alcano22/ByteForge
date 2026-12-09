#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scene/UUID.h"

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

    class PhysicsMaterial3DAsset
    {
    public:
        PhysicsMaterial3DAsset(const UUID handle, const PhysicsMaterial3D& material)
            : m_Handle(handle), m_Material(material) {}

        [[nodiscard]] UUID GetHandle() const { return m_Handle; }
        [[nodiscard]] bool IsFileBacked() const { return m_Handle.IsSet(); }
        [[nodiscard]] const PhysicsMaterial3D& GetMaterial() const { return m_Material; }

    private:
        friend class AssetManager;

        UUID m_Handle;
        PhysicsMaterial3D m_Material;
    };
}
