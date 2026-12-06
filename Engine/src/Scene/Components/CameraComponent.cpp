#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Core/Log.h"
#include "Scripting/ScriptValueJson.h"

#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

namespace ByteForge
{
    using namespace JsonValue;

    namespace
    {
        f32 ReadClamped(const nlohmann::json& json, const char* key, const f32 fallback, const f32 min, const f32 max)
        {
            const f32 value = json.value(key, fallback);
            return std::isfinite(value) ? std::clamp(value, min, max) : fallback;
        }

        f32 ReadUnit(const nlohmann::json& json, const char* key, const f32 fallback)
        {
            return ReadClamped(json, key, fallback, 0.0f, 1.0f);
        }

        BloomSettings ReadBloom(const nlohmann::json& json, const BloomSettings& defaults)
        {
            BloomSettings bloom = defaults;

            const auto it = json.find("bloom");
            if (it == json.end() || !it->is_object()) return bloom;

            bloom.Enabled = it->value("enabled", defaults.Enabled);
            bloom.Intensity = ReadUnit(*it, "intensity", defaults.Intensity);
            bloom.Radius = ReadUnit(*it, "radius", defaults.Radius);

            if (const auto tint = it->find("tint"); tint != it->end() && tint->is_array() && tint->size() == 3)
            {
                for (glm::length_t i = 0; i < 3; ++i)
                {
                    const auto& channel = (*tint)[static_cast<usize>(i)];
                    if (!channel.is_number()) continue;

                    const f32 value = channel.get<f32>();
                    if (std::isfinite(value))
                        bloom.Tint[i] = std::clamp(value, 0.0f, 1.0f);
                }
            }

            if (const auto dirt = it->find("lensDirt"); dirt != it->end() && dirt->is_number_integer())
                bloom.LensDirt = UUID(dirt->get<u64>());
            bloom.LensDirtIntensity = ReadClamped(*it, "lensDirtIntensity", defaults.LensDirtIntensity,
                                                  0.0f, MaxLensDirtIntensity);

            return bloom;
        }
    }

    void CameraComponent::Write(const CameraComponent& component, nlohmann::json& json)
    {
        json["primary"]          = component.Primary;
        json["projection"]       = std::string(magic_enum::enum_name(component.Projection));
        json["orthographicSize"] = component.OrthographicSize;
        json["near"]             = component.OrthographicNear;
        json["far"]              = component.OrthographicFar;
        json["fieldOfView"]      = component.FieldOfView;
        json["perspectiveNear"]  = component.PerspectiveNear;
        json["perspectiveFar"]   = component.PerspectiveFar;
        json["clearColor"]       = ToJson(component.ClearColor);
        json["background"]       = std::string(magic_enum::enum_name(component.Background));
        json["useFixedAspect"]   = component.UseFixedAspect;
        json["fixedAspect"]      = component.FixedAspect;
        json["tonemapper"]       = std::string(magic_enum::enum_name(component.Tonemap.Mode));
        json["exposure"]         = component.Tonemap.Exposure;
        json["antiAliasing"]     = std::string(magic_enum::enum_name(component.Tonemap.AntiAliasing));
        json["sharpness"]        = component.Tonemap.Sharpness;

        const BloomSettings& bloom = component.Tonemap.Bloom;
        json["bloom"] = {
            { "enabled",           bloom.Enabled                                },
            { "intensity",         bloom.Intensity                              },
            { "radius",            bloom.Radius                                 },
            { "tint",              { bloom.Tint.r, bloom.Tint.g, bloom.Tint.b } },
            { "lensDirt",          static_cast<u64>(bloom.LensDirt)             },
            { "lensDirtIntensity", bloom.LensDirtIntensity                      }
        };
    }

    void CameraComponent::Read(CameraComponent& component, const nlohmann::json& json)
    {
        const CameraComponent defaults;
        component.Primary = json.value("primary", defaults.Primary);

        component.Projection = defaults.Projection;
        if (const auto projection = json.find("projection"); projection != json.end() && projection->is_string())
        {
            const std::string name = projection->get<std::string>();
            if (const std::optional<CameraProjection> parsed = magic_enum::enum_cast<CameraProjection>(name))
                component.Projection = *parsed;
            else
                CORE_WARN("Camera: unknown projection '{}', using {}", name, magic_enum::enum_name(defaults.Projection));
        }

        component.OrthographicSize = json.value("orthographicSize", defaults.OrthographicSize);
        component.OrthographicNear = json.value("near", defaults.OrthographicNear);
        component.OrthographicFar  = json.value("far", defaults.OrthographicFar);

        component.FieldOfView     = json.value("fieldOfView", defaults.FieldOfView);
        component.PerspectiveNear = json.value("perspectiveNear", defaults.PerspectiveNear);
        component.PerspectiveFar  = json.value("perspectiveFar", defaults.PerspectiveFar);

        component.Background = defaults.Background;
        if (const auto background = json.find("background"); background != json.end() && background->is_string())
        {
            const std::string name = background->get<std::string>();
            if (const std::optional<CameraBackground> parsed = magic_enum::enum_cast<CameraBackground>(name))
                component.Background = *parsed;
            else
                CORE_WARN("Camera: unknown background '{}', using {}", name, magic_enum::enum_name(defaults.Background));
        }

        if (json.contains("clearColor"))
            component.ClearColor = ToVec4(json.at("clearColor"));

        component.UseFixedAspect = json.value("useFixedAspect", defaults.UseFixedAspect);
        component.FixedAspect    = json.value("fixedAspect", defaults.FixedAspect);

        component.Tonemap.Mode = defaults.Tonemap.Mode;
        if (const auto mode = json.find("tonemapper"); mode != json.end() && mode->is_string())
        {
            const std::string name = mode->get<std::string>();
            if (const std::optional<Tonemapper> parsed = magic_enum::enum_cast<Tonemapper>(name))
                component.Tonemap.Mode = *parsed;
            else
            {
                CORE_WARN("Camera: unknown tonemapper '{}', using {}",
                          name, magic_enum::enum_name(defaults.Tonemap.Mode));
            }
        }
        component.Tonemap.Exposure = json.value("exposure", defaults.Tonemap.Exposure);

        component.Tonemap.AntiAliasing = defaults.Tonemap.AntiAliasing;
        if (const auto mode = json.find("antiAliasing"); mode != json.end() && mode->is_string())
        {
            const std::string name = mode->get<std::string>();
            if (const std::optional<AntiAliasingMode> parsed = magic_enum::enum_cast<AntiAliasingMode>(name))
                component.Tonemap.AntiAliasing = *parsed;
            else
                CORE_WARN("Camera: unknown anti-aliasing '{}', using {}",
                          name, magic_enum::enum_name(defaults.Tonemap.AntiAliasing));
        }

        const f32 sharpness = json.value("sharpness", defaults.Tonemap.Sharpness);
        component.Tonemap.Sharpness = std::isfinite(sharpness) ? std::clamp(sharpness, 0.0f, 1.0f)
                                                               : defaults.Tonemap.Sharpness;

        component.Tonemap.Bloom = ReadBloom(json, defaults.Tonemap.Bloom);
    }
}
