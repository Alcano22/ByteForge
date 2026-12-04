#pragma once

#include "Editor/EditorPanel.h"

#include <Engine/Renderer/Environment.h>

namespace ByteForge
{
    class Scene;

    class LightingPanel : public EditorPanel
    {
    public:
        static constexpr const char* Name = "Lighting";

        explicit LightingPanel(EditorContext& context)
            : EditorPanel(context, Name) {}

        void OnImGuiRender() override;

    private:
        [[nodiscard]] static bool DrawEnvironment(EnvironmentSettings& environment);

    private:
        const Scene* m_Scene = nullptr;
        EnvironmentSettings m_Before;
        bool m_Pending = false;
    };
}
