#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Math/ColorGradient.h"
#include "Engine/Math/FloatCurve.h"
#include "Engine/Scene/UUID.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include <utility>
#include <vector>

namespace ByteForge
{
    inline constexpr const char* ParticleSystemExtension = ".bfparticle";

    inline constexpr u32 MaxParticleCount = 1u << 20;
    inline constexpr u32 MaxFlipbookTiles = 64;

    enum class ParticleShape : u8 { Point, Sphere, Hemisphere, Cone, Box, Circle };
    enum class ParticleSpace : u8 { Local, World };
    enum class ParticleBlend : u8 { Additive, Alpha };

    struct FloatRange
    {
        f32 Min = 0.0f;
        f32 Max = 0.0f;

        bool operator==(const FloatRange&) const = default;
    };

    struct ParticleBurst
    {
        f32 Time = 0.0f;
        u32 Count = 10;

        bool operator==(const ParticleBurst&) const = default;
    };

    struct ParticleEmitterShape
    {
        ParticleShape Shape = ParticleShape::Cone;
        f32 Radius = 0.5f;
        f32 Angle = 25.0f;
        glm::vec3 BoxSize{ 1.0f };
        bool FromSurface = false;

        bool operator==(const ParticleEmitterShape&) const = default;
    };

    struct ParticleSystemData
    {
        f32 Duration = 5.0f;
        bool Looping = true;
        u32 MaxParticles = 1000;
        ParticleSpace Space = ParticleSpace::World;

        f32 RateOverTime = 20.0f;
        std::vector<ParticleBurst> Bursts;

        ParticleEmitterShape Shape;

        FloatRange Lifetime{ 1.0f, 2.0f };
        FloatRange Speed{ 1.0f, 3.0f };
        FloatRange Size{ 0.1f, 0.2f };
        FloatRange Rotation{ 0.0f, 0.0f };
        FloatRange RotationSpeed{ 0.0f, 0.0f };
        glm::vec4 StartColor{ 1.0f };

        f32 GravityScale = 0.0f;
        f32 Drag = 0.0f;

        ColorGradient ColorOverLifetime;
        FloatCurve SizeOverLifetime;

        UUID Texture{ 0 };
        ParticleBlend Blend = ParticleBlend::Additive;
        u32 FlipbookColumns = 1;
        u32 FlipbookRows = 1;
        f32 FlipbookCycles = 1.0f;

        bool operator==(const ParticleSystemData&) const = default;
    };

    struct BYTEFORGE_API ParticleSystemAsset
    {
    public:
        using DataType = ParticleSystemData;

        ParticleSystemAsset(const UUID handle, ParticleSystemData data)
            : m_Handle(handle), m_Data(std::move(data)) {}

        [[nodiscard]] UUID GetHandle() const { return m_Handle; }
        [[nodiscard]] bool IsFileBacked() const { return m_Handle.IsSet(); }
        [[nodiscard]] const ParticleSystemData& GetData() const { return m_Data; }

        [[nodiscard]] u64 GetRevision() const { return m_Revision; }

    private:
        void SetData(ParticleSystemData data)
        {
            m_Data = std::move(data);
            ++m_Revision;
        }

    private:
        template<typename> friend class DocumentStore;

        UUID m_Handle;
        ParticleSystemData m_Data;
        u64 m_Revision = 0;
    };

    [[nodiscard]] BYTEFORGE_API ParticleSystemData SanitizeParticleSystem(ParticleSystemData data);

    [[nodiscard]] BYTEFORGE_API Result<ParticleSystemData> ParseParticleSystem(const nlohmann::json& json);
    [[nodiscard]] BYTEFORGE_API nlohmann::json SerializeParticleSystem(const ParticleSystemData& data);
}
