#include "Editor/EditorActions.h"
#include "Editor/EditorContext.h"
#include "Editor/GameExporter.h"
#include "Editor/HubLauncher.h"
#include "Editor/Panels/SettingsPanel.h"

#include <Engine/Core/Log.h>

#include <array>
#include <format>

namespace ByteForge
{
    namespace
    {
        bool IsEditingDocument(const EditorContext& context)
        {
            return context.IsEditing() && context.ActiveScene != nullptr;
        }

        bool IsEditingScene(const EditorContext& context)
        {
            return IsEditingDocument(context) && !context.Document.IsEditingPrefab();
        }

        const char* OnlyWhileEditing(const EditorContext& context)
        {
            return context.IsEditing() ? nullptr : "Stop the play session first";
        }

        const char* OnlyWhileEditingScene(const EditorContext& context)
        {
            if (const char* reason = OnlyWhileEditing(context))
                return reason;

            return context.Document.IsEditingPrefab() ? "Close the prefab first" : nullptr;
        }

        bool HasEntitySelection(const EditorContext& context)
        {
            return context.ActiveScene != nullptr && context.SelectionContext.GetEntity().IsValid();
        }

        const char* NeedsEntitySelection(const EditorContext&) { return "Select an entity first"; }
    }

    bool EditorAction::IsAvailable(const EditorContext& context) const
    {
        return CanExecute == nullptr || CanExecute(context);
    }

    std::string EditorAction::GetLabel(const EditorContext& context) const
    {
        return DynamicLabel != nullptr ? DynamicLabel(context) : std::string(Name);
    }

    std::string EditorAction::GetShortcutText() const
    {
        if (Shortcut == ImGuiKey_None) return {};

        std::string text;
        if (Shortcut & ImGuiMod_Ctrl)  text += "Ctrl+";
        if (Shortcut & ImGuiMod_Shift) text += "Shift+";
        if (Shortcut & ImGuiMod_Alt)   text += "Alt+";
        text += ImGui::GetKeyName(static_cast<ImGuiKey>(Shortcut & ~ImGuiMod_Mask_));
        return text;
    }

    const char* EditorAction::GetDisabledReason(const EditorContext& context) const
    {
        if (IsAvailable(context) || DisabledReason == nullptr)
            return nullptr;

        return DisabledReason(context);
    }

    std::string EditorAction::GetTooltip(const EditorContext& context) const
    {
        if (const char* reason = GetDisabledReason(context))
            return reason;

        std::string text = GetLabel(context);
        if (const std::string shortcut = GetShortcutText(); !shortcut.empty())
            text += std::format(" ({})", shortcut);
        return text;
    }

    bool EditorAction::IsShortcutPressed(const ImGuiInputFlags flags) const
    {
        return (Shortcut != ImGuiKey_None && ImGui::Shortcut(Shortcut, flags)) ||
               (AlternateShortcut != ImGuiKey_None && ImGui::Shortcut(AlternateShortcut, flags));
    }

    bool EditorAction::TryExecute(EditorContext& context) const
    {
        if (!IsAvailable(context))
            return false;

        Execute(context);
        return true;
    }

    namespace EditorActions
    {
        const EditorAction OpenProject{
            .Name     = "Open Project...",
            .Category = "File",
            .Execute  = [](EditorContext&)
            {
                if (const Result<> launched = HubLauncher::Launch(); !launched)
                    APP_ERROR("Cannot start the hub: {}", launched.error());
            }
        };

        const EditorAction NewScene{
            .Name           = "New Scene",
            .Category       = "File",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiKey_N,
            .Execute        = [](EditorContext& context) { context.Dialogs.RequestNew(); },
            .CanExecute     = IsEditingScene,
            .DisabledReason = OnlyWhileEditingScene
        };

        const EditorAction OpenScene{
            .Name           = "Open Scene...",
            .Category       = "File",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiKey_O,
            .Execute        = [](EditorContext& context) { context.Dialogs.RequestOpenFromDisk(); },
            .CanExecute     = IsEditingScene,
            .DisabledReason = OnlyWhileEditingScene
        };

        const EditorAction SaveScene{
            .Name           = "Save Scene",
            .Category       = "File",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiKey_S,
            .Execute        = [](EditorContext& context) { context.Dialogs.RequestSave(); },
            .CanExecute     = IsEditingDocument,
            .DynamicLabel   = [](const EditorContext& context)
            {
                return std::string(context.Document.IsEditingPrefab() ? "Save Prefab" : "Save Scene");
            },
            .DisabledReason = OnlyWhileEditing
        };

        const EditorAction SaveSceneAs{
            .Name           = "Save Scene As...",
            .Category       = "File",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S,
            .Execute        = [](EditorContext& context) { context.Dialogs.RequestSaveAs(); },
            .CanExecute     = IsEditingScene,
            .DisabledReason = OnlyWhileEditingScene
        };

        const EditorAction SetStartupScene{
            .Name           = "Set as Startup Scene",
            .Category       = "File",
            .Execute        = [](EditorContext& context) { context.Document.SetAsStartupScene(); },
            .CanExecute     = [](const EditorContext& context) { return context.Document.HasFile(); },
            .DisabledReason = [](const EditorContext&) -> const char* { return "Save the scene first"; }
        };

        const EditorAction ExportGame{
            .Name           = "Export Game...",
            .Category       = "File",
            .Execute        = [](EditorContext& context) { ExportGameWithDialog(context); },
            .CanExecute     = [](const EditorContext& context) { return context.IsEditing() && !context.Export.IsRunning(); },
            .DisabledReason = [](const EditorContext& context) -> const char*
            {
                return context.Export.IsRunning() ? "An export is already running" : OnlyWhileEditing(context);
            }
        };

        const EditorAction Undo{
            .Name         = "Undo",
            .Category     = "Edit",
            .Shortcut     = ImGuiMod_Ctrl | ImGuiKey_Z,
            .Execute      = [](EditorContext& context) { context.Undo(); },
            .CanExecute   = [](const EditorContext& context) { return context.IsEditing() && context.History.CanUndo(); },
            .DynamicLabel = [](const EditorContext& context)
            {
                return context.History.CanUndo() ? std::format("Undo {}", context.History.GetUndoName())
                                                 : std::string("Undo");
            }
        };

        const EditorAction Redo{
            .Name              = "Redo",
            .Category          = "Edit",
            .Shortcut          = ImGuiMod_Ctrl | ImGuiKey_Y,
            .AlternateShortcut = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z,
            .Execute           = [](EditorContext& context) { context.Redo(); },
            .CanExecute        = [](const EditorContext& context) { return context.IsEditing() && context.History.CanRedo(); },
            .DynamicLabel      = [](const EditorContext& context)
            {
                return context.History.CanRedo() ? std::format("Redo {}", context.History.GetRedoName())
                                                 : std::string("Redo");
            }
        };

        const EditorAction OpenSettings{
            .Name     = "Settings...",
            .Category = "Edit",
            .Execute  = [](EditorContext& context) { context.Open<SettingsPanel>().ShowPage("General"); }
        };

        const EditorAction CopyEntities{
            .Name           = "Copy",
            .Category       = "Entity",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiKey_C,
            .Scope          = ShortcutScope::Panel,
            .Execute        = [](EditorContext& context)
            {
                context.CopyEntities(context.SelectionContext.GetTopLevelEntities());
            },
            .CanExecute     = HasEntitySelection,
            .DisabledReason = NeedsEntitySelection
        };

        const EditorAction CutEntities{
            .Name           = "Cut",
            .Category       = "Entity",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiKey_X,
            .Scope          = ShortcutScope::Panel,
            .Execute        = [](EditorContext& context)
            {
                const std::vector<Entity> targets = context.SelectionContext.GetTopLevelEntities();
                context.CopyEntities(targets);
                context.DestroyEntities(targets);
            },
            .CanExecute     = HasEntitySelection,
            .DisabledReason = NeedsEntitySelection
        };

        const EditorAction PasteEntities{
            .Name           = "Paste",
            .Category       = "Entity",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiKey_V,
            .Scope          = ShortcutScope::Panel,
            .Execute        = [](EditorContext& context)
            {
                const Entity primary = context.SelectionContext.GetEntity();
                context.PasteEntities(primary.IsValid() ? primary.GetParent() : Entity{});
            },
            .CanExecute     = [](const EditorContext& context)
            {
                return context.ActiveScene != nullptr && EditorContext::CanPasteEntities();
            },
            .DisabledReason = [](const EditorContext&) -> const char* { return "The clipboard holds no entities"; }
        };

        const EditorAction DuplicateEntities{
            .Name           = "Duplicate",
            .Category       = "Entity",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiKey_D,
            .Scope          = ShortcutScope::Panel,
            .Execute        = [](EditorContext& context)
            {
                context.DuplicateEntities(context.SelectionContext.GetTopLevelEntities());
            },
            .CanExecute     = HasEntitySelection,
            .DisabledReason = NeedsEntitySelection
        };

        const EditorAction DeleteEntities{
            .Name           = "Delete",
            .Category       = "Entity",
            .Shortcut       = ImGuiKey_Delete,
            .Scope          = ShortcutScope::Panel,
            .Execute        = [](EditorContext& context)
            {
                context.DestroyEntities(context.SelectionContext.GetTopLevelEntities());
            },
            .CanExecute     = HasEntitySelection,
            .DisabledReason = NeedsEntitySelection
        };

        const EditorAction TogglePlay{
            .Name           = "Play",
            .Category       = "Play",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiKey_P,
            .Execute        = [](EditorContext& context)
            {
                if (context.IsEditing())
                    context.OnScenePlay();
                else
                    context.OnSceneStop();
            },
            .CanExecute     = [](const EditorContext& context) { return !context.IsEditing() || context.CanPlay(); },
            .DynamicLabel   = [](const EditorContext& context) { return std::string(context.IsEditing() ? "Play" : "Stop"); },
            .DisabledReason = [](const EditorContext& context) -> const char*
            {
                if (context.Document.IsEditingPrefab())
                    return "Close the prefab to play the scene";

                return context.Scripts.IsBuilding() ? "Waiting for scripts to compile" : nullptr;
            }
        };

        const EditorAction TogglePause{
            .Name           = "Pause",
            .Category       = "Play",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_P,
            .Execute        = [](EditorContext& context)
            {
                if (context.IsPaused())
                    context.OnSceneResume();
                else
                    context.OnScenePause();
            },
            .CanExecute     = [](const EditorContext& context) { return !context.IsEditing(); },
            .DynamicLabel   = [](const EditorContext& context) { return std::string(context.IsPaused() ? "Resume" : "Pause"); },
            .DisabledReason = [](const EditorContext&) -> const char* { return "Only during play"; }
        };

        const EditorAction Step{
            .Name           = "Step",
            .Category       = "Play",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiMod_Alt | ImGuiKey_P,
            .Execute        = [](EditorContext& context) { context.OnSceneStep(); },
            .CanExecute     = [](const EditorContext& context) { return context.IsPaused(); },
            .DisabledReason = [](const EditorContext&) -> const char* { return "Only while paused"; }
        };

        const EditorAction ReloadScripts{
            .Name           = "Reload Scripts",
            .Category       = "Scripts",
            .Shortcut       = ImGuiMod_Ctrl | ImGuiKey_R,
            .Execute        = [](EditorContext& context) { context.Scripts.RequestReload(); },
            .CanExecute     = [](const EditorContext& context) { return context.IsEditing(); },
            .DisabledReason = OnlyWhileEditing
        };

        const EditorAction OpenScriptProject{
            .Name     = "Open Script Project",
            .Category = "Scripts",
            .Execute  = [](EditorContext& context) { context.CodeEditor.OpenProject(); }
        };

        const EditorAction OpenCommandPalette{
            .Name     = "Command Palette",
            .Category = "View",
            .Shortcut = ImGuiMod_Ctrl | ImGuiKey_K,
            .Execute  = [](EditorContext& context) { context.Palette.Open(); }
        };

        std::span<const EditorAction* const> All()
        {
            static constexpr std::array actions{
                &OpenProject, &NewScene, &OpenScene, &SaveScene, &SaveSceneAs, &SetStartupScene, &ExportGame,
                &Undo, &Redo, &OpenSettings,
                &CopyEntities, &CutEntities, &PasteEntities, &DuplicateEntities, &DeleteEntities,
                &TogglePlay, &TogglePause, &Step,
                &ReloadScripts, &OpenScriptProject,
                &OpenCommandPalette
            };
            return actions;
        }

        void HandleShortcuts(EditorContext& context)
        {
            for (const EditorAction* action : All())
            {
                if (action->Scope != ShortcutScope::Global) continue;

                if (action->IsShortcutPressed(ImGuiInputFlags_RouteGlobal))
                    action->TryExecute(context);
            }
        }
    }
}
