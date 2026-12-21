#pragma once

#include "Editor/EditorPanel.h"

#include <Engine/Scene/UUID.h>
#include <Engine/Scene/Entity.h>

#include <string>
#include <unordered_set>
#include <vector>

namespace ByteForge
{
    class SceneHierarchyPanel : public EditorPanel
    {
    public:
        static constexpr const char* Name = "Scene Hierarchy";

        explicit SceneHierarchyPanel(EditorContext& context)
            : EditorPanel(context, Name) {}

        void OnImGuiRender() override;

    private:
        void DrawEntityNode(Entity entity);
        void DrawRootDropZone() const;
        void DrawCreateMenu() const;
        void HandleShortcuts();

        void HandleClick(Entity entity);
        [[nodiscard]] std::vector<Entity> CollectRange(Entity from, Entity to) const;

        void DrawToolbar();
        bool CollectSearchResults(Entity entity);
        [[nodiscard]] bool IsSearching() const { return !m_Search.empty(); }

        void BeginRename(Entity entity);
        void DrawRenameField();

    private:
        Entity m_RenameTarget;
        std::string m_RenameText;
        bool m_FocusRenameField = false;

        Entity m_PressedEntity;
        Entity m_RangeAnchor;
        std::vector<Entity> m_VisibleOrder;
        std::vector<Entity> m_NextVisibleOrder;
        std::string m_Search;
        std::unordered_set<UUID> m_SearchMatches;
        std::unordered_set<UUID> m_SearchVisible;
    };
}
