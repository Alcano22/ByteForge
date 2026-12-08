#include "Engine/Scene/SceneSerializer.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Entity.h"
#include "Engine/Scene/Components.h"
#include "Engine/Scene/ComponentRegistry.h"
#include "Engine/Core/Log.h"
#include "Engine/Core/FileSystem.h"
#include "Scripting/ScriptValueJson.h"

#include <magic_enum/magic_enum.hpp>

#include <cmath>
#include <format>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>

namespace ByteForge
{
    namespace
    {
        bool IsAmbientLight(const nlohmann::json& entityJson)
        {
            const auto light = entityJson.find("light3D");
            if (light == entityJson.end() || !light->is_object())
                return false;

            const auto type = light->find("type");
            return type != light->end() && type->is_string() && type->get<std::string>() == "Ambient";
        }

        void ReadComponents(const Entity entity, const nlohmann::json& entityJson)
        {
            entity.GetComponent<TagComponent>().Tag = entityJson.value("tag", std::string("Entity"));

            if (IsAmbientLight(entityJson))
            {
                nlohmann::json withoutLight = entityJson;
                withoutLight.erase("light3D");
                ComponentRegistry::ReadAll(entity, withoutLight);
                return;
            }

            ComponentRegistry::ReadAll(entity, entityJson);
        }

        nlohmann::json WriteAmbientOcclusion(const AmbientOcclusionSettings& occlusion)
        {
            return nlohmann::json{
                { "enabled",           occlusion.Enabled           },
                { "radius",            occlusion.Radius            },
                { "intensity",         occlusion.Intensity         },
                { "halfResolution",    occlusion.HalfResolution    },
                { "specularOcclusion", occlusion.SpecularOcclusion }
            };
        }

        AmbientOcclusionSettings ReadAmbientOcclusion(const nlohmann::json& json)
        {
            AmbientOcclusionSettings occlusion;
            if (!json.is_object()) return occlusion;

            occlusion.Enabled = json.value("enabled", occlusion.Enabled);
            occlusion.HalfResolution = json.value("halfResolution", occlusion.HalfResolution);
            occlusion.SpecularOcclusion = json.value("specularOcclusion", occlusion.SpecularOcclusion);

            const f32 radius = json.value("radius", occlusion.Radius);
            occlusion.Radius = std::isfinite(radius)
                             ? std::clamp(radius, MinAmbientOcclusionRadius, MaxAmbientOcclusionRadius)
                             : occlusion.Radius;

            const f32 intensity = json.value("intensity", occlusion.Intensity);
            occlusion.Intensity = std::isfinite(intensity)
                                ? std::clamp(intensity, 0.0f, MaxAmbientOcclusionIntensity)
                                : occlusion.Intensity;

            return occlusion;
        }

        nlohmann::json WriteEnvironment(const EnvironmentSettings& environment)
        {
            return nlohmann::json{
                { "mode",             std::string(magic_enum::enum_name(environment.Mode)) },
                { "color",            JsonValue::ToJson(environment.Color)                 },
                { "skyColor",         JsonValue::ToJson(environment.Sky.SkyColor)          },
                { "horizonColor",     JsonValue::ToJson(environment.Sky.HorizonColor)      },
                { "groundColor",      JsonValue::ToJson(environment.Sky.GroundColor)       },
                { "sunSize",          environment.Sky.SunSize                              },
                { "map",              static_cast<u64>(environment.Map)                    },
                { "rotation",         environment.Rotation                                 },
                { "intensity",        environment.Intensity                                },
                { "ambientOcclusion", WriteAmbientOcclusion(environment.AmbientOcclusion)  }
            };
        }

        EnvironmentSettings ReadEnvironment(const nlohmann::json& json)
        {
            EnvironmentSettings environment;
            if (!json.is_object()) return environment;

            if (const auto mode = json.find("mode"); mode != json.end() && mode->is_string())
            {
                const std::string name = mode->get<std::string>();
                if (const std::optional<EnvironmentMode> parsed = magic_enum::enum_cast<EnvironmentMode>(name))
                    environment.Mode = *parsed;
                else
                    CORE_WARN("Scene: unknown environment mode '{}', using {}", name,
                              magic_enum::enum_name(environment.Mode));
            }

            const auto color = [&json](const char* key, const glm::vec3& fallback)
            {
                return json.contains(key) ? JsonValue::ToVec3(json.at(key)) : fallback;
            };
            environment.Color            = color("color", environment.Color);
            environment.Sky.SkyColor     = color("skyColor", environment.Sky.SkyColor);
            environment.Sky.HorizonColor = color("horizonColor", environment.Sky.HorizonColor);
            environment.Sky.GroundColor  = color("groundColor", environment.Sky.GroundColor);

            const f32 sunSize = json.value("sunSize", environment.Sky.SunSize);
            environment.Sky.SunSize = std::isfinite(sunSize) ? std::clamp(sunSize, 0.0f, MaxSunSize)
                                                             : environment.Sky.SunSize;

            if (const auto map = json.find("map"); map != json.end() && map->is_number_unsigned())
                environment.Map = UUID(map->get<u64>());

            const f32 rotation = json.value("rotation", environment.Rotation);
            environment.Rotation = std::isfinite(rotation) ? std::remainder(rotation, 360.0f) : 0.0f;

            const f32 intensity = json.value("intensity", environment.Intensity);
            environment.Intensity = std::isfinite(intensity) ? std::max(intensity, 0.0f) : environment.Intensity;

            if (const auto occlusion = json.find("ambientOcclusion"); occlusion != json.end())
                environment.AmbientOcclusion = ReadAmbientOcclusion(*occlusion);

            return environment;
        }

        Entity CreateFromJson(Scene& scene, const nlohmann::json& data)
        {
            const Entity entity = scene.CreateEntityWithUUID(UUID(data.at("uuid").get<u64>()),
                                                             data.value("tag", std::string("Entity")));

            ReadComponents(entity, data);
            return entity;
        }

        void LinkToParent(const Scene& scene, const Entity entity, const nlohmann::json& data)
        {
            if (!data.contains("parent")) return;

            const Entity parent = scene.FindEntityByUUID(UUID(data.at("parent").get<u64>()));
            if (!parent.IsValid() || parent == entity || parent.IsDescendantOf(entity)) return;

            entity.SetParent(parent, false);
        }

        void SerializeHierarchy(const Entity entity, nlohmann::json& out)
        {
            out.push_back(SceneSerializer::SerializeEntity(entity));

            for (const Entity child : entity.GetChildren())
                SerializeHierarchy(child, out);
        }
    }

    nlohmann::json SceneSerializer::Serialize(Scene& scene)
    {
        nlohmann::json data;
        data["version"]     = 1;
        data["environment"] = WriteEnvironment(scene.GetEnvironment());
        data["entities"]    = nlohmann::json::array();

        for (const Entity root : scene.GetRootEntities())
            SerializeHierarchy(root, data["entities"]);

        return data;
    }

    void SceneSerializer::Deserialize(Scene& scene, const nlohmann::json& data)
    {
        scene.Clear();

        const bool hasEnvironment = data.contains("environment");
        scene.GetEnvironment() = hasEnvironment ? ReadEnvironment(data.at("environment")) : EnvironmentSettings{};

        if (!data.contains("entities")) return;

        glm::vec3 ambient(0.0f);
        usize ambientLights = 0;

        for (const auto& entityJson : data.at("entities"))
        {
            if (IsAmbientLight(entityJson))
            {
                const nlohmann::json& light = entityJson.at("light3D");
                const glm::vec3 color = light.contains("color") ? JsonValue::ToVec3(light.at("color")) : glm::vec3(1.0f);
                const f32 intensity = light.value("intensity", 1.0f);
                if (std::isfinite(intensity))
                    ambient += glm::max(color, glm::vec3(0.0f)) * std::max(intensity, 0.0f);
                ++ambientLights;
            }

            CreateFromJson(scene, entityJson);
        }

        for (const auto& entityJson : data.at("entities"))
        {
            const Entity entity = scene.FindEntityByUUID(UUID(entityJson.at("uuid").get<u64>()));
            LinkToParent(scene, entity, entityJson);
        }

        if (ambientLights == 0) return;

        if (hasEnvironment)
        {
            CORE_WARN("Scene: {} ambient light(s) were left out, the scene environment lights from all sides now",
                      ambientLights);
            return;
        }

        EnvironmentSettings& environment = scene.GetEnvironment();
        environment.Mode = EnvironmentMode::Color;
        environment.Color = ambient;
        environment.Intensity = 1.0f;
        CORE_INFO("Scene: {} ambient light(s) were turned into the scene environment (Lighting window); "
                  "save the scene to keep it", ambientLights);
    }

    void SceneSerializer::SerializeToFile(Scene& scene, const fs::path& file)
    {
        if (const auto written = WriteJsonFile(file, Serialize(scene)); !written)
            throw Error("SceneSerializer::SerializeToFile: {}", written.error());
    }

    bool SceneSerializer::DeserializeFromFile(Scene& scene, const fs::path& file)
    {
        const Result<nlohmann::json> data = ReadJsonFile(file);
        if (!data)
            return false;

        Deserialize(scene, *data);
        return true;
    }

    nlohmann::json SceneSerializer::SerializeEntity(const Entity entity)
    {
        nlohmann::json entityJson;
        entityJson["uuid"] = static_cast<u64>(entity.GetUUID());
        entityJson["tag"] = entity.GetTag();

        if (const Entity parent = entity.GetParent(); parent.IsValid())
            entityJson["parent"] = static_cast<u64>(parent.GetUUID());

        ComponentRegistry::WriteAll(entity, entityJson);

        return entityJson;
    }

    Entity SceneSerializer::DeserializeEntity(Scene& scene, const nlohmann::json& data)
    {
        const Entity entity = CreateFromJson(scene, data);
        LinkToParent(scene, entity, data);
        return entity;
    }

    void SceneSerializer::ApplyEntity(const Entity entity, const nlohmann::json& data)
    {
        ComponentRegistry::RemoveAll(entity);
        ReadComponents(entity, data);
    }

    nlohmann::json SceneSerializer::SerializeSubtree(const Entity root)
    {
        nlohmann::json entities = nlohmann::json::array();
        SerializeHierarchy(root, entities);
        return entities;
    }

    Entity SceneSerializer::DeserializeSubtree(Scene& scene, const nlohmann::json& entities)
    {
        Entity root;

        for (const auto& entityJson : entities)
        {
            const Entity entity = DeserializeEntity(scene, entityJson);
            if (!root.IsValid())
                root = entity;
        }

        return root;
    }
}
