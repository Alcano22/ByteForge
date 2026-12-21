#pragma once

#include <nlohmann/json.hpp>

#include <functional>

namespace ByteForge::EditorState
{
    [[nodiscard]] nlohmann::json Read();

    void Update(const std::function<void(nlohmann::json&)>& change);
}
