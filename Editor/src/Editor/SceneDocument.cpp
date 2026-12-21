#include "Editor/SceneDocument.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorPaths.h"
#include "Editor/EditorState.h"
#include "Editor/Commands/EntityCommands.h"

#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/Prefab.h>
#include <Engine/Core/Application.h>
#include <Engine/Core/Log.h>
#include <Engine/Core/FileSystem.h>
#include <Engine/Project/Project.h>
#include <Engine/Project/ProjectSettings.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>

#include <nlohmann/json.hpp>

#include <cstdint>
#include <exception>
#include <format>
#include <system_error>
#include <utility>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr const char* WindowTitle = "ByteForge Editor";

        constexpr usize MaxRecentScenes = 10;

        fs::path GetAssetPath(const UUID handle)
        {
            AssetMetadata metadata;
            return AssetRegistry::TryGetMetadata(handle, metadata) ? metadata.Path : fs::path{};
        }
    }

    void SceneDocument::New()
    {
        m_Context.ActiveScene->Clear();
        m_Handle.reset();
        ResetEditorState();
    }

    bool SceneDocument::Open(const UUID scene)
    {
        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(scene, metadata) || metadata.Type != AssetType::Scene)
        {
            APP_ERROR("Cannot open asset {}: it is not a scene", static_cast<u64>(scene));
            return false;
        }

        const std::string name = ToGenericUtf8(metadata.Path);

        try
        {
            if (!SceneSerializer::DeserializeFromFile(*m_Context.ActiveScene, AssetRegistry::Resolve(scene)))
            {
                APP_ERROR("Could not read scene '{}'", name);
                return false;
            }

            Prefab::SyncAllInstances(*m_Context.ActiveScene);
        } catch (const std::exception& e)
        {
            APP_ERROR("Scene '{}' is broken: {}", name, e.what());
            return false;
        }

        m_Handle = scene;
        ResetEditorState();
        RememberAsLast();

        APP_INFO("Opened scene '{}'", name);
        return true;
    }

    bool SceneDocument::OpenLast()
    {
        const nlohmann::json state = EditorState::Read();
        if (!state.contains("lastScene") || !state.at("lastScene").is_number_unsigned())
            return false;

        const UUID scene(state.at("lastScene").get<u64>());

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(scene, metadata))
            return false;

        return Open(scene);
    }

    bool SceneDocument::OpenStartScene()
    {
        const Result<ProjectSettings> settings = Project::GetActive().LoadSettings();
        if (!settings || !settings->StartScene.IsSet())
            return false;

        AssetMetadata metadata;
        if (!AssetRegistry::TryGetMetadata(settings->StartScene, metadata))
            return false;

        return Open(settings->StartScene);
    }

    std::vector<UUID> SceneDocument::GetRecentScenes()
    {
        const nlohmann::json state = EditorState::Read();
        const auto recent = state.find("recentScenes");
        if (recent == state.end() || !recent->is_array())
            return {};

        std::vector<UUID> scenes;
        for (const nlohmann::json& entry : *recent)
        {
            if (!entry.is_number_unsigned()) continue;

            const UUID scene(entry.get<u64>());

            AssetMetadata metadata;
            if (AssetRegistry::TryGetMetadata(scene, metadata) && metadata.Type == AssetType::Scene)
                scenes.push_back(scene);
        }
        return scenes;
    }

    void SceneDocument::ClearRecentScenes()
    {
        EditorState::Update([](nlohmann::json& state) { state.erase("recentScenes"); });
    }

    bool SceneDocument::Save()
    {
        if (m_PrefabStage)
            return SavePrefab();

        if (!m_Handle)
            return false;

        return Write(AssetRegistry::Resolve(*m_Handle));
    }

    bool SceneDocument::SaveAs(const fs::path& relativePath)
    {
        if (m_PrefabStage)
        {
            APP_WARN("Close the prefab before saving the scene under a new name");
            return false;
        }

        const fs::path absolutePath = AssetRegistry::GetAssetRoot() / relativePath;

        std::error_code error;
        fs::create_directories(absolutePath.parent_path(), error);

        if (!Write(absolutePath))
            return false;

        m_Handle = AssetRegistry::Import(relativePath);
        RememberAsLast();
        return true;
    }

    bool SceneDocument::OpenPrefab(const UUID prefab)
    {
        if (!m_Context.IsEditing() || m_Context.ActiveScene == nullptr)
        {
            APP_WARN("Stop the play session to edit a prefab");
            return false;
        }

        if (m_PrefabStage && m_PrefabStage->Prefab == prefab)
            return true;

        ClosePrefab();

        Scene& scene = *m_Context.ActiveScene;

        Prefab::RecordOverrides(scene);
        nlohmann::json snapshot = SceneSerializer::Serialize(scene);

        scene.Clear();
        const Result<Entity> root = Prefab::LoadForEditing(scene, prefab);
        if (!root)
        {
            SceneSerializer::Deserialize(scene, snapshot);
            APP_ERROR("Cannot open prefab: {}", root.error());
            return false;
        }

        m_PrefabStage = PrefabStage{
            .Prefab        = prefab,
            .SceneSnapshot = std::move(snapshot),
            .SceneHistory  = std::exchange(m_Context.History, CommandHistory{})
        };

        m_Context.SelectionContext.ClearEntity();
        m_Context.SelectionContext.Select(*root);

        APP_INFO("Editing prefab '{}'", ToGenericUtf8(GetAssetPath(prefab)));
        return true;
    }

    void SceneDocument::ClosePrefab()
    {
        if (!m_PrefabStage) return;

        PrefabStage stage = std::move(*m_PrefabStage);
        m_PrefabStage.reset();

        Scene& scene = *m_Context.ActiveScene;
        SceneSerializer::Deserialize(scene, stage.SceneSnapshot);

        m_Context.History = std::move(stage.SceneHistory);
        m_Context.SelectionContext.ClearEntity();

        if (!stage.Saved) return;

        const usize updated = Prefab::SyncInstances(scene, stage.Prefab);
        if (updated == 0) return;

        const std::string name = ToUtf8(GetAssetPath(stage.Prefab).stem());
        m_Context.History.Record(MakeScope<SceneSnapshotCommand>(scene, std::format("Update '{}' instances", name),
                                                                 std::move(stage.SceneSnapshot),
                                                                 SceneSerializer::Serialize(scene)));

        APP_INFO("Updated {} instance(s) of '{}'", updated, name);
    }

    std::optional<UUID> SceneDocument::GetPrefab() const
    {
        return m_PrefabStage ? std::optional(m_PrefabStage->Prefab) : std::nullopt;
    }

    std::string SceneDocument::GetSceneName() const
    {
        const fs::path path = m_Handle ? GetAssetPath(*m_Handle) : fs::path{};
        return path.empty() ? "Untitled" : ToUtf8(path.stem());
    }

    bool SceneDocument::SetAsStartupScene() const
    {
        if (!m_Handle)
            return false;

        const Project& project = Project::GetActive();

        Result<ProjectSettings> settings = project.LoadSettings();
        if (!settings)
        {
            APP_ERROR("Could not read project file: {}", settings.error());
            return false;
        }

        settings->StartScene = *m_Handle;

        if (const auto saved = project.SaveSettings(*settings); !saved)
        {
            APP_ERROR("Could not write project file: {}", saved.error());
            return false;
        }

        APP_INFO("'{}' is now the startup scene", ToGenericUtf8(GetAssetPath(*m_Handle)));
        return true;
    }

    bool SceneDocument::IsDirty() const { return m_Context.History.IsDirty(); }

    fs::path SceneDocument::GetPath() const
    {
        if (m_PrefabStage)
            return GetAssetPath(m_PrefabStage->Prefab);

        return m_Handle ? GetAssetPath(*m_Handle) : fs::path{};
    }

    fs::path SceneDocument::GetScenePath() const
    {
        return m_Handle ? GetAssetPath(*m_Handle) : fs::path{};
    }

    std::string SceneDocument::GetName() const
    {
        const fs::path path = GetPath();
        return path.empty() ? "Untitled" : ToUtf8(path.stem());
    }

    void SceneDocument::Update() const
    {
        Application::Get().GetWindow().SetTitle(std::format("{} - {} - {}{}{}", WindowTitle,
                                                            Project::GetActive().GetName(), GetName(),
                                                            IsEditingPrefab() ? " (Prefab)" : "",
                                                            IsDirty() ? "*" : ""));
    }

    fs::path SceneDocument::ToScenePath(const std::string_view name)
    {
        fs::path path = PathFromUtf8(name);
        if (path.extension() != Extension)
            path += Extension;
        return path.lexically_normal();
    }

    bool SceneDocument::Write(const fs::path& absolutePath)
    {
        if (!m_Context.IsEditing())
        {
            APP_ERROR("Scenes can only be saved while editing");
            return false;
        }

        try
        {
            Prefab::RecordOverrides(*m_Context.ActiveScene);
            SceneSerializer::SerializeToFile(*m_Context.ActiveScene, absolutePath);
        } catch (const std::exception& e)
        {
            APP_ERROR("Could not save scene: {}", e.what());
            return false;
        }

        m_Context.History.MarkClean();
        APP_INFO("Scene saved to '{}'", ToGenericUtf8(absolutePath));
        return true;
    }

    bool SceneDocument::SavePrefab()
    {
        const std::vector<Entity> roots = m_Context.ActiveScene->GetRootEntities();
        if (roots.size() != 1)
        {
            APP_ERROR("A prefab needs exactly one root entity (found {}); move the others below the root",
                      roots.size());
            return false;
        }

        if (const auto saved = Prefab::Save(m_PrefabStage->Prefab, roots.front()); !saved)
        {
            APP_ERROR("Could not save prefab: {}", saved.error());
            return false;
        }

        m_PrefabStage->Saved = true;
        m_Context.History.MarkClean();

        APP_INFO("Prefab saved to '{}'", ToGenericUtf8(GetPath()));
        return true;
    }

    void SceneDocument::ResetEditorState() const
    {
        m_Context.SelectionContext.ClearEntity();
        m_Context.History.Clear();
        m_Context.History.MarkClean();
    }

    void SceneDocument::RememberAsLast() const
    {
        const u64 scene = static_cast<u64>(*m_Handle);
        EditorState::Update([scene](nlohmann::json& state)
        {
            state["lastScene"] = scene;

            std::vector<u64> recent{ scene };
            if (const auto previous = state.find("recentScenes"); previous != state.end() && previous->is_array())
            {
                for (const nlohmann::json& entry : *previous)
                {
                    if (recent.size() >= MaxRecentScenes) break;
                    if (entry.is_number_unsigned() && entry.get<u64>() != scene)
                        recent.push_back(entry.get<u64>());
                }
            }
            state["recentScenes"] = recent;
        });
    }
}
