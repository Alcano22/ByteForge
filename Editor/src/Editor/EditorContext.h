#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/EditorLayouts.h"
#include "Editor/SceneState.h"
#include "Editor/Selection.h"
#include "Editor/EditorIcons.h"
#include "Editor/EditorFonts.h"
#include "Editor/ScriptProject.h"
#include "Editor/ScriptBuildProgress.h"
#include "Editor/SceneDocument.h"
#include "Editor/SceneDialogs.h"
#include "Editor/GameExporter.h"
#include "Editor/PopupManager.h"
#include "Editor/AssetOperations.h"
#include "Editor/FileDrop.h"
#include "Editor/Shell/CommandPalette.h"
#include "Editor/Theme/ThemeManager.h"
#include "Editor/Tooling/CodeEditorLauncher.h"
#include "Editor/Commands/CommandHistory.h"
#include "Editor/Tilemap/TileBrush.h"
#include "Editor/Inspectors/AudioSourcePreview.h"
#include "Editor/Viewport/ParticleSystemPreview.h"
#include "Editor/Thumbnails/ThumbnailCache.h"

#include <Engine/Core/Core.h>
#include <Engine/Core/Timestep.h>
#include <Engine/Assets/RenderPipeline.h>
#include <Engine/Input/InputActionSystem.h>
#include <Engine/Project/Project.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/UUID.h>

#include <nlohmann/json.hpp>
#include <glm/glm.hpp>

#include <type_traits>
#include <typeindex>
#include <utility>
#include <vector>
#include <functional>
#include <string>
#include <filesystem>

namespace ByteForge
{
    class Scene;

    enum class PrefabOverrideScope : u8;

    class EditorContext
    {
    public:
        template<typename T, typename... Args>
        T& Open(Args&&... args)
        {
            static_assert(std::is_base_of_v<EditorPanel, T>, "T must derive from EditorPanel");

            if (T* existing = TryGet<T>())
            {
                existing->SetOpen(true);
                return *existing;
            }

            auto panel = MakeScope<T>(*this, std::forward<Args>(args)...);
            T& ref = *panel;
            m_Panels.emplace_back(std::type_index(typeid(T)), std::move(panel));
            return ref;
        }

        template<typename T>
        void Close()
        {
            if (T* existing = TryGet<T>())
                existing->SetOpen(false);
        }

        template<typename T>
        [[nodiscard]] bool IsOpen() const
        {
            const T* existing = TryGet<T>();
            return existing != nullptr && existing->IsOpen();
        }

        void OnUpdate(const Timestep ts)
        {
            Layouts.Update();
            Export.Update();
            Scripts.Update(IsEditing());
            m_ScriptBuildProgress.Update(*this);
            Document.Update();
            FlushDeferred();
            UpdateScene(ts);

            AudioPreview.Update(IsEditing() ? SelectionContext.GetEntity() : Entity{});
            ParticlePreview.Update(ActiveScene, SelectionContext.GetEntity(), IsEditing(), ts.GetSeconds());
            Thumbnails.Update();

            for (const auto& [type, panel] : m_Panels)
            {
                if (panel->IsOpen())
                    panel->OnUpdate(ts);
            }
        }

        void OnImGuiRender() const
        {
            for (usize i = 0; i < m_Panels.size(); ++i)
            {
                EditorPanel& panel = *m_Panels[i].second;
                if (panel.IsOpen())
                    panel.OnImGuiRender();
            }
        }

        void UpdateScene(Timestep ts);

        void OnScenePlay();
        void OnSceneStop();
        void OnScenePause();
        void OnSceneResume();
        void OnSceneStep();

        [[nodiscard]] bool IsPlaying() const { return State == SceneState::Play; }
        [[nodiscard]] bool IsPaused() const { return State == SceneState::Pause; }
        [[nodiscard]] bool IsEditing() const { return State == SceneState::Edit; }

        [[nodiscard]] bool CanPlay() const
        {
            return IsEditing() && ActiveScene != nullptr && !Scripts.IsBuilding() && !Document.IsEditingPrefab();
        }

        [[nodiscard]] bool ConsumeStepRequest()
        {
            if (!m_StepRequested)
                return false;

            m_StepRequested = false;
            return true;
        }

        static void ApplyTextureSettings(UUID handle, const TextureAssetSettings& settings);

        void CreateEntity(std::string name, std::function<void(Entity)> setup = {});
        void RenameEntity(Entity entity, std::string name);

        void MoveEntity(const Entity entity, const Entity newParent, const i32 index = -1)
        {
            MoveEntities({ entity }, newParent, index);
        }
        void MoveEntities(std::vector<Entity> entities, Entity newParent, i32 index = -1);

        void DuplicateEntity(const Entity entity) { DuplicateEntities({ entity }); }
        void DuplicateEntities(std::vector<Entity> entities);

        void DestroyEntity(const Entity entity) { DestroyEntities({ entity }); }
        void DestroyEntities(std::vector<Entity> entities);

        void CopyEntities(const std::vector<Entity>& entities) const;
        void PasteEntities(Entity parent = {});
        [[nodiscard]] static bool CanPasteEntities();

        void InstantiatePrefab(UUID handle, Entity parent = {}, std::optional<glm::vec2> position = std::nullopt);
        void InstantiateModel(UUID handle, Entity parent = {}, std::optional<glm::vec2> position = std::nullopt);

        Result<UUID> CreatePrefab(Entity root, const fs::path& relativePath);
        void UnpackPrefab(Entity entity);
        void ApplyPrefabOverrides(Entity entity, PrefabOverrideScope scope, std::string path = {});
        void RevertPrefabOverrides(Entity entity, PrefabOverrideScope scope, std::string path = {});

        [[nodiscard]] RenderPipelineData GetRenderPipeline() const
        {
            return ResolveRenderPipeline(ProjectRenderPipeline, LegacyShadows);
        }

        bool Undo();
        bool Redo();

        template<typename Fn>
        void ForEachPanel(Fn&& fn) const
        {
            for (const auto& [type, panel] : m_Panels)
                fn(*panel);
        }

        void Defer(std::function<void()> action);

    private:
        template<typename T>
        [[nodiscard]] T* TryGet() const
        {
            const auto typeIndex = std::type_index(typeid(T));
            for (const auto& [type, panel] : m_Panels)
            {
                if (type == typeIndex)
                    return static_cast<T*>(panel.get());
            }
            return nullptr;
        }

        void FlushDeferred();

        [[nodiscard]] std::string MakeUniqueName(const std::string& name) const;

        void RecordIfEditing(Scope<EditorCommand> command);
        void DropInvalidSelection();

        Scope<EditorCommand> MoveNow(Entity entity, Entity newParent, i32 index);

    public:
        InputActionSystem InputActions;

        Scene* ActiveScene = nullptr;
        SceneDocument Document{ *this };
        AssetOperations Assets{ *this };
        FileDrop ExternalFiles;
        PopupManager Popups;
        CommandPalette Palette;
        SceneDialogs Dialogs{ *this };
        EditorLayouts Layouts;
        ThemeManager Themes;
        CodeEditorLauncher CodeEditor;
        ExportTask Export;
        Selection SelectionContext;
        CommandHistory History;
        TileBrush Brush;
        AudioSourcePreview AudioPreview;
        ParticleSystemPreview ParticlePreview;
        SceneState State = SceneState::Edit;
        EditorIcons Icons;
        ThumbnailCache Thumbnails;
        EditorFonts Fonts;
        ScriptProject Scripts{ Project::GetActive().GetRoot() };

        glm::vec2 GameViewSize{ 1280.0f, 720.0f };
        UUID ProjectRenderPipeline{ 0 };
        ShadowSettings LegacyShadows;

    private:
        std::vector<std::pair<std::type_index, Scope<EditorPanel>>> m_Panels;

        nlohmann::json m_EditSceneSnapshot;
        bool m_StepRequested = false;

        std::vector<std::function<void()>> m_Deferred;

        ScriptBuildProgress m_ScriptBuildProgress;
    };
}
