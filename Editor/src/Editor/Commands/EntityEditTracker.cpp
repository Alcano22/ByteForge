#include "Editor/Commands/EntityEditTracker.h"
#include "Editor/Commands/CommandHistory.h"
#include "Editor/Commands/EntityCommands.h"

#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string>
#include <utility>
#include <vector>

namespace ByteForge
{
    void EntityEditTracker::Begin(const std::span<const Entity> entities, CommandHistory& history)
    {
        if (m_Pending && m_Pending->EntityIds != IdsOf(entities))
            Flush(history);

        m_FrameStart = Serialize(entities);
    }

    void EntityEditTracker::End(const std::span<const Entity> entities, CommandHistory& history)
    {
        const bool valid = !entities.empty() &&
                           std::ranges::all_of(entities, [](const Entity entity) { return entity.IsValid(); });
        if (!valid)
        {
            m_Pending.reset();
            return;
        }

        nlohmann::json current = Serialize(entities);

        if (!m_Pending && current != m_FrameStart)
        {
            m_Pending = PendingEdit{
                .OwnerScene = &entities.front().GetScene(),
                .EntityIds  = IdsOf(entities),
                .Before     = std::move(m_FrameStart),
                .Revision   = history.GetRevision()
            };
        }

        if (m_Pending && !ImGui::IsAnyItemActive())
            Commit(history, std::move(current));
    }

    void EntityEditTracker::Flush(CommandHistory& history)
    {
        if (!m_Pending) return;

        std::vector<Entity> entities;
        entities.reserve(m_Pending->EntityIds.size());

        for (const UUID id : m_Pending->EntityIds)
        {
            const Entity entity = m_Pending->OwnerScene->FindEntityByUUID(id);
            if (!entity.IsValid())
            {
                m_Pending.reset();
                return;
            }
            entities.push_back(entity);
        }

        Commit(history, Serialize(entities));
    }

    void EntityEditTracker::Commit(CommandHistory& history, nlohmann::json after)
    {
        PendingEdit pending = std::move(*m_Pending);
        m_Pending.reset();

        if (pending.Revision != history.GetRevision() || pending.Before == after) return;

        if (after.size() == 1)
        {
            const std::string name = std::format("Edit '{}'", after[0].value("tag", std::string("Entity")));
            history.Record(MakeScope<ModifyEntityCommand>(*pending.OwnerScene, name,
                                                          std::move(pending.Before[0]), std::move(after[0])));
            return;
        }

        const std::string name = std::format("Edit {} Entities", after.size());
        history.Record(MakeScope<ModifyEntitiesCommand>(*pending.OwnerScene, name,
                                                        std::move(pending.Before), std::move(after)));
    }

    nlohmann::json EntityEditTracker::Serialize(const std::span<const Entity> entities)
    {
        nlohmann::json array = nlohmann::json::array();
        for (const Entity entity : entities)
            array.push_back(SceneSerializer::SerializeEntity(entity));
        return array;
    }

    std::vector<UUID> EntityEditTracker::IdsOf(const std::span<const Entity> entities)
    {
        std::vector<UUID> ids;
        ids.reserve(entities.size());
        for (const Entity entity : entities)
            ids.push_back(entity.GetUUID());
        return ids;
    }
}
