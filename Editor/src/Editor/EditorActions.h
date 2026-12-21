#pragma once

#include <Engine/Core/Core.h>

#include <imgui.h>

#include <span>
#include <string>

namespace ByteForge
{
    class EditorContext;

    enum class ShortcutScope : u8 { Global, Panel };

    struct EditorAction
    {
        const char* Name = nullptr;
        const char* Category = "General";
        ImGuiKeyChord Shortcut = ImGuiKey_None;
        ImGuiKeyChord AlternateShortcut = ImGuiKey_None;
        ShortcutScope Scope = ShortcutScope::Global;

        void (*Execute)(EditorContext&) = nullptr;

        bool (*CanExecute)(const EditorContext&) = nullptr;

        std::string (*DynamicLabel)(const EditorContext&) = nullptr;

        const char* (*DisabledReason)(const EditorContext&) = nullptr;

        [[nodiscard]] bool IsAvailable(const EditorContext& context) const;
        [[nodiscard]] std::string GetLabel(const EditorContext& context) const;
        [[nodiscard]] std::string GetShortcutText() const;

        [[nodiscard]] const char* GetDisabledReason(const EditorContext& context) const;

        [[nodiscard]] std::string GetTooltip(const EditorContext& context) const;

        [[nodiscard]] bool IsShortcutPressed(ImGuiInputFlags flags = ImGuiInputFlags_None) const;

        bool TryExecute(EditorContext& context) const;
    };

    namespace EditorActions
    {
        extern const EditorAction OpenProject;
        extern const EditorAction NewScene;
        extern const EditorAction OpenScene;
        extern const EditorAction SaveScene;
        extern const EditorAction SaveSceneAs;
        extern const EditorAction SetStartupScene;
        extern const EditorAction ExportGame;

        extern const EditorAction Undo;
        extern const EditorAction Redo;
        extern const EditorAction OpenSettings;

        extern const EditorAction CopyEntities;
        extern const EditorAction CutEntities;
        extern const EditorAction PasteEntities;
        extern const EditorAction DuplicateEntities;
        extern const EditorAction DeleteEntities;

        extern const EditorAction TogglePlay;
        extern const EditorAction TogglePause;
        extern const EditorAction Step;

        extern const EditorAction ReloadScripts;
        extern const EditorAction OpenScriptProject;

        extern const EditorAction OpenCommandPalette;

        [[nodiscard]] std::span<const EditorAction* const> All();

        void HandleShortcuts(EditorContext& context);
    }
}
