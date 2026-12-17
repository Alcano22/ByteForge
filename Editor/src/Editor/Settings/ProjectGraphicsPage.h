#pragma once

#include "Editor/Settings/SettingsPage.h"

#include <Engine/Core/Core.h>
#include <Engine/Scene/UUID.h>
#include <Engine/Renderer/ShadowSettings.h>

#include <filesystem>
#include <string>

namespace ByteForge
{
    class ProjectGraphicsPage final : public SettingsPage
    {
    public:
        [[nodiscard]] const char* GetName() const override { return "Graphics"; }
        [[nodiscard]] SettingsGroup GetGroup() const override { return SettingsGroup::Project; }
        [[nodiscard]] bool HasUnsavedChanges() const override { return m_Dirty; }

        void Draw(EditorContext& context) override;

    private:
        void DrawLegacyShadows();
        void CreatePipelineAsset(EditorContext& context);

        void Reload(EditorContext& context);
        void Apply(EditorContext& context);

        [[nodiscard]] static fs::path GetFile();
        [[nodiscard]] static fs::file_time_type ReadFileTime();

    private:
        bool m_VSync = true;
        UUID m_RenderPipeline{ 0 };
        ShadowSettings m_Shadows;

        std::string m_Error;
        fs::file_time_type m_FileTime{};
        bool m_Loaded = false;
        bool m_Dirty = false;
    };
}
