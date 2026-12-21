#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/Previews/AssetPreviewArea.h"
#include "Editor/Commands/EntityEditTracker.h"

#include <Engine/Scene/Entity.h>

#include <nlohmann/json_fwd.hpp>

#include <span>

namespace ByteForge
{
    struct InspectorSection;

    class InspectorPanel : public EditorPanel
    {
    public:
        static constexpr const char* Name = "Inspector";

        explicit InspectorPanel(EditorContext& context)
            : EditorPanel(context, Name) {}

        void OnUpdate(Timestep) override;

        void OnImGuiRender() override;

    private:
        void DrawEntity(Entity entity) const;
        void DrawEntities(Entity primary, std::span<const Entity> others) const;
        void DrawSection(const InspectorSection& section, Entity entity, const nlohmann::json& overrides,
                         std::span<const Entity> others = {}) const;
        void DrawPrefabBar(Entity entity, const nlohmann::json& overrides) const;
        void DrawAsset(UUID handle);

        static void DrawHeader(Entity entity);
        static void DrawMultiHeader(Entity primary, std::span<const Entity> others);
        static void DrawAddComponentPopup(std::span<const Entity> entities);

    private:
        EntityEditTracker m_EditTracker;
        AssetPreviewArea m_Preview;
        f32 m_PreviewHeight = 280.0f;
    };
}
