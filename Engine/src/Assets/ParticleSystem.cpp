#include "Engine/Assets/ParticleSystem.h"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace ByteForge
{
    namespace
    {
        constexpr u32 FormatVersion = 1;
        constexpr f32 MinDuration = 0.01f;
        constexpr f32 MinLifetime = 0.01f;

        f32 Finite(const f32 value, const f32 fallback)
        {
            return std::isfinite(value) ? value : fallback;
        }

        FloatRange Ordered(FloatRange range, const FloatRange& fallback)
        {
            range.Min = Finite(range.Min, fallback.Min);
            range.Max = Finite(range.Max, fallback.Max);
            if (range.Min > range.Max)
                std::swap(range.Min, range.Max);
            return range;
        }

        FloatRange AtLeast(FloatRange range, const f32 minimum)
        {
            range.Min = std::max(range.Min, minimum);
            range.Max = std::max(range.Max, range.Min);
            return range;
        }

        const nlohmann::json& Section(const nlohmann::json& json, const char* key)
        {
            static const nlohmann::json empty = nlohmann::json::object();
            const auto it = json.find(key);
            return it != json.end() && it->is_object() ? *it : empty;
        }

        nlohmann::json ToJson(const FloatRange& range) { return { range.Min, range.Max }; }

        FloatRange ReadRange(const nlohmann::json& section, const char* key, const FloatRange& fallback)
        {
            const auto it = section.find(key);
            if (it == section.end() || !it->is_array() || it->size() != 2)
                return fallback;
            return { it->at(0).get<f32>(), it->at(1).get<f32>() };
        }

        template<typename TVec>
        TVec ReadVector(const nlohmann::json& section, const char* key, const TVec& fallback)
        {
            const auto it = section.find(key);
            if (it == section.end() || !it->is_array() || it->size() != TVec::length())
                return fallback;

            TVec result;
            for (glm::length_t i = 0; i < TVec::length(); ++i)
                result[i] = it->at(static_cast<usize>(i)).template get<f32>();
            return result;
        }

        template<typename TEnum>
        TEnum ReadEnum(const nlohmann::json& section, const char* key, const TEnum fallback)
        {
            return magic_enum::enum_cast<TEnum>(section.value(key, std::string())).value_or(fallback);
        }

        template<typename TEnum>
        std::string EnumName(const TEnum value) { return std::string(magic_enum::enum_name(value)); }
    }

    ParticleSystemData SanitizeParticleSystem(ParticleSystemData data)
    {
        const ParticleSystemData defaults;

        data.Duration = std::max(Finite(data.Duration, defaults.Duration), MinDuration);
        data.MaxParticles = std::clamp(data.MaxParticles, 1u, MaxParticleCount);

        data.RateOverTime = std::max(Finite(data.RateOverTime, 0.0f), 0.0f);
        for (ParticleBurst& burst : data.Bursts)
        {
            burst.Time = std::clamp(Finite(burst.Time, 0.0f), 0.0f, data.Duration);
            burst.Count = std::min(burst.Count, data.MaxParticles);
        }
        std::ranges::stable_sort(data.Bursts, {}, &ParticleBurst::Time);

        ParticleEmitterShape& shape = data.Shape;
        shape.Radius = std::max(Finite(shape.Radius, defaults.Shape.Radius), 0.0f);
        shape.Angle = std::clamp(Finite(shape.Angle, defaults.Shape.Angle), 0.0f, 90.0f);
        for (glm::length_t i = 0; i < 3; ++i)
            shape.BoxSize[i] = std::max(Finite(shape.BoxSize[i], 1.0f), 0.0f);

        data.Lifetime = AtLeast(Ordered(data.Lifetime, defaults.Lifetime), MinLifetime);
        data.Speed = Ordered(data.Speed, defaults.Speed);
        data.Size = AtLeast(Ordered(data.Size, defaults.Size), 0.0f);
        data.Rotation = Ordered(data.Rotation, defaults.Rotation);
        data.RotationSpeed = Ordered(data.RotationSpeed, defaults.RotationSpeed);
        for (glm::length_t i = 0; i < 4; ++i)
            data.StartColor[i] = std::max(Finite(data.StartColor[i], 1.0f), 0.0f);

        data.GravityScale = Finite(data.GravityScale, 0.0f);
        data.Drag = std::max(Finite(data.Drag, 0.0f), 0.0f);

        data.FlipbookColumns = std::clamp(data.FlipbookColumns, 1u, MaxFlipbookTiles);
        data.FlipbookRows = std::clamp(data.FlipbookRows, 1u, MaxFlipbookTiles);
        data.FlipbookCycles = std::max(Finite(data.FlipbookCycles, 1.0f), 0.0f);

        return data;
    }

    Result<ParticleSystemData> ParseParticleSystem(const nlohmann::json& json)
    {
        if (!json.is_object())
            return Unexpected("expected a JSON object");

        try
        {
            ParticleSystemData data;

            const nlohmann::json& main = Section(json, "main");
            data.Duration     = main.value("duration", data.Duration);
            data.Looping      = main.value("looping", data.Looping);
            data.MaxParticles = main.value("maxParticles", data.MaxParticles);
            data.Space        = ReadEnum(main, "space", data.Space);

            const nlohmann::json& emission = Section(json, "emission");
            data.RateOverTime = emission.value("rate", data.RateOverTime);
            if (const auto bursts = emission.find("bursts"); bursts != emission.end() && bursts->is_array())
            {
                for (const nlohmann::json& burst : *bursts)
                {
                    if (!burst.is_object()) continue;
                    data.Bursts.push_back({ .Time = burst.value("time", 0.0f), .Count = burst.value("count", 10u) });
                }
            }

            const nlohmann::json& shape = Section(json, "shape");
            data.Shape.Shape       = ReadEnum(shape, "type", data.Shape.Shape);
            data.Shape.Radius      = shape.value("radius", data.Shape.Radius);
            data.Shape.Angle       = shape.value("angle", data.Shape.Angle);
            data.Shape.BoxSize     = ReadVector(shape, "boxSize", data.Shape.BoxSize);
            data.Shape.FromSurface = shape.value("fromSurface", data.Shape.FromSurface);

            const nlohmann::json& start = Section(json, "start");
            data.Lifetime      = ReadRange(start, "lifetime", data.Lifetime);
            data.Speed         = ReadRange(start, "speed", data.Speed);
            data.Size          = ReadRange(start, "size", data.Size);
            data.Rotation      = ReadRange(start, "rotation", data.Rotation);
            data.RotationSpeed = ReadRange(start, "rotationSpeed", data.RotationSpeed);
            data.StartColor    = ReadVector(start, "color", data.StartColor);

            const nlohmann::json& forces = Section(json, "forces");
            data.GravityScale = forces.value("gravityScale", data.GravityScale);
            data.Drag         = forces.value("drag", data.Drag);

            const nlohmann::json& overLifetime = Section(json, "overLifetime");
            if (const auto color = overLifetime.find("color"); color != overLifetime.end())
                data.ColorOverLifetime = ParseColorGradient(*color);
            if (const auto size = overLifetime.find("size"); size != overLifetime.end())
                data.SizeOverLifetime = ParseFloatCurve(*size);

            const nlohmann::json& renderer = Section(json, "renderer");
            data.Texture = UUID(renderer.value("texture", u64{ 0 }));
            data.Blend   = ReadEnum(renderer, "blend", data.Blend);

            const nlohmann::json& flipbook = Section(renderer, "flipbook");
            data.FlipbookColumns = flipbook.value("columns", data.FlipbookColumns);
            data.FlipbookRows    = flipbook.value("rows", data.FlipbookRows);
            data.FlipbookCycles  = flipbook.value("cycles", data.FlipbookCycles);

            return SanitizeParticleSystem(std::move(data));
        } catch (const nlohmann::json::exception& e)
        {
            return Unexpected(e.what());
        }
    }

    nlohmann::json SerializeParticleSystem(const ParticleSystemData& data)
    {
        nlohmann::json bursts = nlohmann::json::array();
        for (const ParticleBurst& burst : data.Bursts)
            bursts.push_back({ { "time", burst.Time }, { "count", burst.Count } });

        const glm::vec3& box = data.Shape.BoxSize;
        const glm::vec4& color = data.StartColor;

        return nlohmann::json{
            { "version", FormatVersion },
            { "main", {
                { "duration",     data.Duration       },
                { "looping",      data.Looping        },
                { "maxParticles", data.MaxParticles   },
                { "space",        EnumName(data.Space) }
            } },
            { "emission", {
                { "rate",   data.RateOverTime },
                { "bursts", bursts            }
            } },
            { "shape", {
                { "type",        EnumName(data.Shape.Shape) },
                { "radius",      data.Shape.Radius          },
                { "angle",       data.Shape.Angle           },
                { "boxSize",     { box.x, box.y, box.z }    },
                { "fromSurface", data.Shape.FromSurface     }
            } },
            { "start", {
                { "lifetime",      ToJson(data.Lifetime)                  },
                { "speed",         ToJson(data.Speed)                     },
                { "size",          ToJson(data.Size)                      },
                { "rotation",      ToJson(data.Rotation)                  },
                { "rotationSpeed", ToJson(data.RotationSpeed)             },
                { "color",         { color.r, color.g, color.b, color.a } }
            } },
            { "forces", {
                { "gravityScale", data.GravityScale },
                { "drag",         data.Drag         }
            } },
            { "overLifetime", {
                { "color", SerializeColorGradient(data.ColorOverLifetime) },
                { "size",  SerializeFloatCurve(data.SizeOverLifetime)     }
            } },
            { "renderer", {
                { "texture",  static_cast<u64>(data.Texture) },
                { "blend",    EnumName(data.Blend)           },
                { "flipbook", {
                    { "columns", data.FlipbookColumns },
                    { "rows",    data.FlipbookRows    },
                    { "cycles",  data.FlipbookCycles  }
                } }
            } }
        };
    }
}
