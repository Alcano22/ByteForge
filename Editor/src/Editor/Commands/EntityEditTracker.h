#pragma once

#include <Engine/Scene/Entity.h>
#include <Engine/Scene/UUID.h>

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace ByteForge
{
    class CommandHistory;
    class Scene;

    class EntityEditTracker
    {
    public:
        void Begin(std::span<const Entity> entities, CommandHistory& history);
        void End(std::span<const Entity> entities, CommandHistory& history);

        void Flush(CommandHistory& history);

        void Cancel() { m_Pending.reset(); }

    private:
        void Commit(CommandHistory& history, nlohmann::json after);

        [[nodiscard]] static nlohmann::json Serialize(std::span<const Entity> entities);
        [[nodiscard]] static std::vector<UUID> IdsOf(std::span<const Entity> entities);

    private:
        struct PendingEdit
        {
            Scene* OwnerScene = nullptr;
            std::vector<UUID> EntityIds;
            nlohmann::json Before;
            u64 Revision = 0;
        };

        nlohmann::json m_FrameStart;
        std::optional<PendingEdit> m_Pending;
    };
}
