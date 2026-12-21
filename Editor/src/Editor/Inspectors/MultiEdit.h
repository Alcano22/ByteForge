#pragma once

#include <Engine/Core/Core.h>
#include <Engine/Scene/Entity.h>

#include <nlohmann/json_fwd.hpp>

#include <span>

namespace ByteForge::MultiEdit
{
    void PropagateChanges(const nlohmann::json& before, const nlohmann::json& after, std::span<const Entity> targets);

    [[nodiscard]] bool HasMixedValues(u32 componentType, Entity source, std::span<const Entity> targets);
}
