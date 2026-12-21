#pragma once

#include <nlohmann/json.hpp>

#include <optional>
#include <string>

namespace ByteForge::EditorClipboard
{
    [[nodiscard]] std::optional<nlohmann::json> GetEntities();
    void SetEntities(nlohmann::json subtrees);

    struct ComponentValues
    {
        std::string Key;
        nlohmann::json Data;
    };

    [[nodiscard]] std::optional<ComponentValues> GetComponent();
    void SetComponent(const ComponentValues& values);
}
