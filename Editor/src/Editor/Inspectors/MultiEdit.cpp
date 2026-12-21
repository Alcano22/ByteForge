#include "Editor/Inspectors/MultiEdit.h"

#include <Engine/Scene/ComponentRegistry.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <string>
#include <string_view>

namespace ByteForge::MultiEdit
{
    namespace
    {
        std::string FirstToken(const std::string_view path)
        {
            if (path.size() < 2 || path.front() != '/')
                return {};

            const usize end = path.find('/', 1);
            std::string token(path.substr(1, end == std::string_view::npos ? std::string_view::npos : end - 1));

            for (usize i = 0; (i = token.find("~1", i)) != std::string::npos; ++i)
                token.replace(i, 2, "/");
            for (usize i = 0; (i = token.find("~0", i)) != std::string::npos; ++i)
                token.replace(i, 2, "~");

            return token;
        }

        void ApplyLenient(nlohmann::json& target, const nlohmann::json& patch, const nlohmann::json& source)
        {
            for (const nlohmann::json& operation : patch)
            {
                try
                {
                    target = target.patch(nlohmann::json::array({ operation }));
                } catch (const nlohmann::json::exception&)
                {
                    const std::string field = FirstToken(operation.value("path", std::string{}));

                    if (field.empty() || !target.is_object() || !source.is_object())
                        target = source;
                    else if (source.contains(field))
                        target[field] = source.at(field);
                    else
                        target.erase(field);
                }
            }
        }

        nlohmann::json WriteComponent(const ComponentDescriptor& descriptor, const Entity entity)
        {
            nlohmann::json json = nlohmann::json::object();
            descriptor.Write(entity, json);
            return json;
        }
    }

    void PropagateChanges(const nlohmann::json& before, const nlohmann::json& after,
                          const std::span<const Entity> targets)
    {
        if (targets.empty() || before == after) return;

        for (const auto& item : after.items())
        {
            const ComponentDescriptor* descriptor = ComponentRegistry::Find(item.key());
            if (descriptor == nullptr || descriptor->Hidden) continue;

            const auto previous = before.find(item.key());
            if (previous == before.end() || *previous == item.value()) continue;

            const nlohmann::json patch = nlohmann::json::diff(*previous, item.value());

            for (const Entity target : targets)
            {
                if (!target.IsValid() || !descriptor->Has(target)) continue;

                nlohmann::json value = WriteComponent(*descriptor, target);
                ApplyLenient(value, patch, item.value());
                descriptor->Read(target, value);
            }
        }
    }

    bool HasMixedValues(const u32 componentType, const Entity source, const std::span<const Entity> targets)
    {
        const ComponentDescriptor* descriptor = ComponentRegistry::FindByType(componentType);
        if (descriptor == nullptr) return false;

        const nlohmann::json reference = WriteComponent(*descriptor, source);

        return std::ranges::any_of(targets, [&](const Entity target)
        {
            return target.IsValid() && descriptor->Has(target) && WriteComponent(*descriptor, target) != reference;
        });
    }
}
