#pragma once

#include <Engine/Core/Log.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/UUID.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <utility>
#include <vector>

namespace ByteForge
{
    struct EntitySelection
    {
        std::vector<Entity> Entities;
    };

    struct AssetSelection
    {
        UUID Handle;
    };

    struct LogSelection
    {
        LogEntry Entry;
    };

    [[nodiscard]] inline std::vector<Entity> FilterTopLevel(const std::span<const Entity> entities)
    {
        std::vector<Entity> topLevel;
        for (const Entity entity : entities)
        {
            if (!entity.IsValid()) continue;

            const bool covered = std::ranges::any_of(entities, [entity](const Entity other)
            {
                return other != entity && entity.IsDescendantOf(other);
            });

            if (!covered && std::ranges::find(topLevel, entity) == topLevel.end())
                topLevel.push_back(entity);
        }
        return topLevel;
    }

    class Selection
    {
    public:
        using Value = std::variant<std::monostate, EntitySelection, AssetSelection, LogSelection>;

        void Clear() { Set(std::monostate{}); }

        void Select(const Entity entity)
        {
            if (!entity.IsValid())
            {
                Clear();
                return;
            }

            Set(EntitySelection{ { entity } });
        }

        void SelectEntities(const std::vector<Entity>& entities)
        {
            std::vector<Entity> unique;
            unique.reserve(entities.size());

            for (const Entity entity : entities)
            {
                if (!entity.IsValid()) continue;

                std::erase(unique, entity);
                unique.push_back(entity);
            }

            if (unique.empty())
            {
                Clear();
                return;
            }

            Set(EntitySelection{ std::move(unique) });
        }

        void ToggleEntity(const Entity entity)
        {
            if (!entity.IsValid()) return;

            const std::span<const Entity> current = GetEntities();
            std::vector<Entity> entities(current.begin(), current.end());

            if (std::erase(entities, entity) == 0)
                entities.push_back(entity);

            SelectEntities(entities);
        }

        template<typename Predicate>
        void RemoveEntitiesIf(Predicate predicate)
        {
            const auto* selection = std::get_if<EntitySelection>(&m_Value);
            if (selection == nullptr) return;

            std::vector<Entity> remaining = selection->Entities;
            if (std::erase_if(remaining, predicate) == 0) return;

            SelectEntities(remaining);
        }

        void SelectAsset(const UUID handle) { Set(AssetSelection{ handle }); }
        void SelectLogEntry(LogEntry entry) { Set(LogSelection{ std::move(entry) }); }

        void ClearEntity()
        {
            if (std::holds_alternative<EntitySelection>(m_Value))
                Clear();
        }

        [[nodiscard]] const Value& Get() const { return m_Value; }
        [[nodiscard]] u64 GetRevision() const { return m_Revision; }

        [[nodiscard]] Entity GetEntity() const
        {
            const std::span<const Entity> entities = GetEntities();
            return entities.empty() ? Entity{} : entities.back();
        }

        [[nodiscard]] std::span<const Entity> GetEntities() const
        {
            const auto* selection = std::get_if<EntitySelection>(&m_Value);
            if (selection == nullptr)
                return {};
            return selection->Entities;
        }

        [[nodiscard]] usize GetEntityCount() const { return GetEntities().size(); }

        [[nodiscard]] std::vector<Entity> GetTopLevelEntities() const { return FilterTopLevel(GetEntities()); }

        [[nodiscard]] std::optional<UUID> GetAsset() const
        {
            const auto* asset = std::get_if<AssetSelection>(&m_Value);
            if (asset == nullptr)
                return std::nullopt;
            return asset->Handle;
        }

        [[nodiscard]] const LogEntry* GetLogEntry() const
        {
            const auto* log = std::get_if<LogSelection>(&m_Value);
            return log != nullptr ? &log->Entry : nullptr;
        }

        [[nodiscard]] bool IsEntity(const Entity entity) const
        {
            return std::ranges::find(GetEntities(), entity) != GetEntities().end();
        }

        [[nodiscard]] bool IsPrimaryEntity(const Entity entity) const
        {
            return entity.IsValid() && GetEntity() == entity;
        }

        [[nodiscard]] bool IsAsset(const UUID handle) const
        {
            const auto* selected = std::get_if<AssetSelection>(&m_Value);
            return selected != nullptr && selected->Handle == handle;
        }

        [[nodiscard]] bool IsLogEntry(const u64 id) const
        {
            const LogEntry* entry = GetLogEntry();
            return entry != nullptr && entry->Id == id;
        }

    private:
        void Set(Value value)
        {
            m_Value = std::move(value);
            ++m_Revision;
        }

    private:
        Value m_Value;
        u64 m_Revision = 0;
    };
}
