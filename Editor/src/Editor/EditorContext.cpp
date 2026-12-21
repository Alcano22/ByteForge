#include "Editor/EditorContext.h"
#include "Editor/EditorClipboard.h"
#include "Editor/Commands/CompositeCommand.h"
#include "Editor/Commands/EntityCommands.h"
#include "Editor/Panels/GamePanel.h"

#include <Engine/Core/Log.h>
#include <Engine/Core/GameWindow.h>
#include <Engine/Assets/AssetManager.h>
#include <Engine/Assets/AssetRegistry.h>
#include <Engine/Assets/Prefab.h>
#include <Engine/Assets/Model.h>
#include <Engine/Audio/AudioEngine.h>
#include <Engine/Project/ProjectSettings.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneSerializer.h>
#include <Engine/Scene/Components.h>

#include <algorithm>
#include <cctype>
#include <exception>
#include <format>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace ByteForge
{
    namespace
    {
        std::string DescribeOverrides(const Entity entity, const PrefabOverrideScope scope, const std::string_view path)
        {
            switch (scope)
            {
                case PrefabOverrideScope::Path:
                    return std::format("'{}' {}", entity.GetTag(), path.substr(1));
                case PrefabOverrideScope::Entity:
                    return std::format("'{}'", entity.GetTag());
                case PrefabOverrideScope::Instance:
                    return std::format("Instance '{}'", Prefab::GetInstanceRoot(entity).GetTag());
            }
            return {};
        }

        Ref<InputActionsAsset> LoadProjectInputActions()
        {
            const Result<ProjectSettings> settings = Project::GetActive().LoadSettings();
            if (!settings)
            {
                APP_WARN("Cannot read the project settings, playing without input actions: {}", settings.error());
                return nullptr;
            }

            if (!settings->InputActions.IsSet())
                return nullptr;

            return AssetManager::Load<InputActionsAsset>(settings->InputActions);
        }

        void CollectHierarchyOrder(const Entity entity, std::unordered_map<UUID, usize>& order)
        {
            order.emplace(entity.GetUUID(), order.size());
            for (const Entity child : entity.GetChildren())
                CollectHierarchyOrder(child, order);
        }

        void SortByHierarchyOrder(Scene& scene, std::vector<Entity>& entities)
        {
            std::unordered_map<UUID, usize> order;
            for (const Entity root : scene.GetRootEntities())
                CollectHierarchyOrder(root, order);

            std::ranges::sort(entities, {}, [&order](const Entity entity) { return order.at(entity.GetUUID()); });
        }
    }

    void EditorContext::UpdateScene(const Timestep ts)
    {
        if (ActiveScene == nullptr) return;

        if (IsPlaying())
        {
            InputActions.Update(RawInputSource{});
            ActiveScene->OnUpdateRuntime(ts);
        } else if (IsPaused() && ConsumeStepRequest())
        {
            InputActions.Update(RawInputSource{});
            ActiveScene->OnStepRuntime();
        }

        if (GameWindow::TakeFullscreenRequest())
            APP_INFO("Fullscreen only works in the exported game");

        if (GameWindow::TakeQuitRequest())
            OnSceneStop();
    }

    void EditorContext::OnScenePlay()
    {
        if (!CanPlay()) return;

        m_EditSceneSnapshot = SceneSerializer::Serialize(*ActiveScene);

        InputActions.SetActions(LoadProjectInputActions());
        ActiveScene->SetInputActions(&InputActions);

        GameWindow::Reset();
        ActiveScene->OnRuntimeStart();
        SelectionContext.ClearEntity();
        State = SceneState::Play;

        Open<GamePanel>().RequestFocus();
    }

    void EditorContext::OnSceneStop()
    {
        if (State == SceneState::Edit || ActiveScene == nullptr) return;

        ActiveScene->OnRuntimeStop();
        GameWindow::Reset();

        ActiveScene->SetInputActions(nullptr);
        InputActions.SetActions(nullptr);

        SceneSerializer::Deserialize(*ActiveScene, m_EditSceneSnapshot);
        m_EditSceneSnapshot = nlohmann::json();
        m_StepRequested = false;
        SelectionContext.ClearEntity();
        State = SceneState::Edit;
    }

    void EditorContext::OnScenePause()
    {
        if (State != SceneState::Play) return;

        State = SceneState::Pause;
        AudioEngine::Get().SetPaused(AudioBus::Game, true);
    }

    void EditorContext::OnSceneResume()
    {
        if (State != SceneState::Pause) return;

        State = SceneState::Play;
        AudioEngine::Get().SetPaused(AudioBus::Game, false);
    }

    void EditorContext::OnSceneStep()
    {
        if (State == SceneState::Pause)
            m_StepRequested = true;
    }

    void EditorContext::ApplyTextureSettings(const UUID handle, const TextureAssetSettings& settings)
    {
        AssetMetadata before;
        const TextureAssetSettings* stored = AssetRegistry::TryGetMetadata(handle, before)
                                           ? before.GetSettings<TextureAssetSettings>() : nullptr;
        const bool resample = stored == nullptr || stored->Sampling != settings.Sampling ||
                                                   stored->Type != settings.Type;

        if (!AssetRegistry::SetSettings(handle, settings)) return;

        if (resample)
            AssetManager::Reload(handle);
        else
            AssetManager::ReloadSprites(handle);
    }

    void EditorContext::CreateEntity(std::string name, std::function<void(Entity)> setup)
    {
        Defer([this, name = std::move(name), setup = std::move(setup)]
        {
            if (ActiveScene == nullptr) return;

            const Entity entity = ActiveScene->CreateEntity(MakeUniqueName(name));
            if (setup)
                setup(entity);

            RecordIfEditing(MakeScope<CreateEntityCommand>(*ActiveScene, std::format("Create '{}'", entity.GetTag()),
                                                           SceneSerializer::SerializeSubtree(entity)));
            SelectionContext.Select(entity);
        });
    }

    void EditorContext::RenameEntity(const Entity entity, std::string name)
    {
        if (!entity.IsValid() || name.empty() || entity.GetTag() == name) return;

        nlohmann::json before = SceneSerializer::SerializeEntity(entity);
        const std::string label = std::format("Rename '{}' to '{}'", entity.GetTag(), name);

        entity.GetComponent<TagComponent>().Tag = std::move(name);

        RecordIfEditing(MakeScope<ModifyEntityCommand>(entity.GetScene(), label, std::move(before),
                                                       SceneSerializer::SerializeEntity(entity)));
    }

    void EditorContext::MoveEntities(std::vector<Entity> entities, const Entity newParent, const i32 index)
    {
        Defer([this, entities = std::move(entities), newParent, index]
        {
            if (ActiveScene == nullptr) return;

            std::vector<Entity> roots = FilterTopLevel(entities);
            SortByHierarchyOrder(*ActiveScene, roots);

            std::vector<Scope<EditorCommand>> commands;
            Entity previous;

            for (const Entity entity : roots)
            {
                const i32 target = index >= 0 && previous.IsValid() ? ActiveScene->GetSiblingIndex(previous) + 1 : index;

                if (Scope<EditorCommand> command = MoveNow(entity, newParent, target))
                    commands.push_back(std::move(command));

                if (ActiveScene->GetParent(entity) == newParent)
                    previous = entity;
            }

            if (commands.empty()) return;

            RecordIfEditing(MakeBatchCommand(std::format("Move {} Entities", commands.size()), std::move(commands)));
        });
    }

    void EditorContext::DuplicateEntities(std::vector<Entity> entities)
    {
        Defer([this, entities = std::move(entities)]
        {
            if (ActiveScene == nullptr) return;

            const Entity primary = SelectionContext.GetEntity();

            std::vector<Scope<EditorCommand>> commands;
            std::vector<Entity> copies;
            Entity primaryCopy;

            for (const Entity entity : FilterTopLevel(entities))
            {
                const Entity copy = ActiveScene->DuplicateEntity(entity);
                copy.GetComponent<TagComponent>().Tag = MakeUniqueName(entity.GetTag());

                if (const auto* link = copy.TryGetComponent<PrefabInstanceComponent>(); link != nullptr && !link->Root)
                    Prefab::Unlink(copy);

                commands.push_back(MakeScope<CreateEntityCommand>(*ActiveScene,
                                                                  std::format("Duplicate '{}'", entity.GetTag()),
                                                                  SceneSerializer::SerializeSubtree(copy)));
                copies.push_back(copy);

                if (entity == primary)
                    primaryCopy = copy;
            }

            if (copies.empty()) return;

            if (primaryCopy.IsValid())
            {
                std::erase(copies, primaryCopy);
                copies.push_back(primaryCopy);
            }

            RecordIfEditing(MakeBatchCommand(std::format("Duplicate {} Entities", copies.size()), std::move(commands)));
            SelectionContext.SelectEntities(copies);
        });
    }

    void EditorContext::DestroyEntities(std::vector<Entity> entities)
    {
        Defer([this, entities = std::move(entities)]
        {
            if (ActiveScene == nullptr) return;

            const std::vector<Entity> roots = FilterTopLevel(entities);
            if (roots.empty()) return;

            SelectionContext.RemoveEntitiesIf([&roots](const Entity selected)
            {
                return std::ranges::any_of(roots, [selected](const Entity root)
                {
                    return selected == root || selected.IsDescendantOf(root);
                });
            });

            if (!IsEditing())
            {
                for (const Entity root : roots)
                    ActiveScene->DestroyEntity(root);
                return;
            }

            std::vector<Scope<EditorCommand>> commands;
            commands.reserve(roots.size());
            for (const Entity root : roots)
            {
                commands.push_back(MakeScope<DestroyEntityCommand>(*ActiveScene, std::format("Delete '{}'", root.GetTag()),
                                                                   SceneSerializer::SerializeSubtree(root)));
            }

            History.Execute(MakeBatchCommand(std::format("Delete {} Entities", roots.size()), std::move(commands)));
        });
    }

    void EditorContext::CopyEntities(const std::vector<Entity>& entities) const
    {
        if (ActiveScene == nullptr) return;

        std::vector<Entity> roots = FilterTopLevel(entities);
        if (roots.empty()) return;

        SortByHierarchyOrder(*ActiveScene, roots);

        nlohmann::json subtrees = nlohmann::json::array();
        for (const Entity root : roots)
        {
            nlohmann::json subtree = SceneSerializer::SerializeSubtree(root);

            nlohmann::json& rootJson = subtree.at(0);
            rootJson.erase("parent");
            TransformComponent::Write(root.GetWorldTransform(), rootJson["transform"]);

            subtrees.push_back(std::move(subtree));
        }

        EditorClipboard::SetEntities(std::move(subtrees));
        APP_INFO("Copied {} {}", roots.size(), roots.size() == 1 ? "entity" : "entities");
    }

    void EditorContext::PasteEntities(const Entity parent)
    {
        Defer([this, parent]
        {
            if (ActiveScene == nullptr) return;

            const std::optional<nlohmann::json> subtrees = EditorClipboard::GetEntities();
            if (!subtrees || subtrees->empty()) return;

            Scene scratch;
            std::vector<Entity> sources;
            try
            {
                for (const nlohmann::json& subtree : *subtrees)
                {
                    if (const Entity root = SceneSerializer::DeserializeSubtree(scratch, subtree); root.IsValid())
                        sources.push_back(root);
                }
            } catch (const std::exception& e)
            {
                APP_ERROR("Cannot paste: {}", e.what());
                return;
            }

            if (sources.empty()) return;

            const std::vector<Entity> pasted = ActiveScene->CopySubtrees(sources);
            std::vector<Scope<EditorCommand>> commands;
            commands.reserve(pasted.size());

            for (const Entity copy : pasted)
            {
                TagComponent& tag = copy.GetComponent<TagComponent>();
                const std::string name = std::move(tag.Tag);
                tag.Tag.clear();
                tag.Tag = MakeUniqueName(name);

                if (const auto* link = copy.TryGetComponent<PrefabInstanceComponent>(); link != nullptr && !link->Root)
                    Prefab::Unlink(copy);

                if (parent.IsValid())
                    copy.SetParent(parent, true);

                commands.push_back(MakeScope<CreateEntityCommand>(*ActiveScene, std::format("Paste '{}'", copy.GetTag()),
                                                                  SceneSerializer::SerializeSubtree(copy)));
            }

            RecordIfEditing(MakeBatchCommand(std::format("Paste {} Entities", pasted.size()), std::move(commands)));
            SelectionContext.SelectEntities(pasted);
        });
    }

    bool EditorContext::CanPasteEntities() { return EditorClipboard::GetEntities().has_value(); }

    void EditorContext::InstantiatePrefab(const UUID handle, const Entity parent,
                                          const std::optional<glm::vec2> position)
    {
        Defer([this, handle, parent, position]
        {
            if (ActiveScene == nullptr) return;

            if (Document.GetPrefab() == handle)
            {
                APP_WARN("A prefab cannot contain itself");
                return;
            }

            const auto instance = Prefab::Instantiate(*ActiveScene, handle, parent, position);
            if (!instance)
            {
                APP_ERROR("Cannot instantiate prefab: {}", instance.error());
                return;
            }

            const Entity root = *instance;

            TagComponent& tag = root.GetComponent<TagComponent>();
            const std::string name = std::move(tag.Tag);
            tag.Tag.clear();
            tag.Tag = MakeUniqueName(name);

            RecordIfEditing(MakeScope<CreateEntityCommand>(*ActiveScene,
                                                           std::format("Instantiate '{}'", root.GetTag()),
                                                           SceneSerializer::SerializeSubtree(root)));
            SelectionContext.Select(root);
        });
    }

    void EditorContext::InstantiateModel(const UUID handle, const Entity parent,
                                         const std::optional<glm::vec2> position)
    {
        Defer([this, handle, parent, position]
        {
            if (ActiveScene == nullptr) return;

            AssetMetadata metadata;
            if (!AssetRegistry::TryGetMetadata(handle, metadata) || metadata.Type != AssetType::Model)
            {
                APP_ERROR("Cannot instantiate model {}: it is missing", static_cast<u64>(handle));
                return;
            }

            const Ref<const ModelData> model = AssetManager::LoadModel(handle);
            if (model->Nodes.empty())
            {
                APP_WARN("'{}' has nothing to instantiate", ToGenericUtf8(metadata.Path));
                return;
            }

            const Entity root = CreateModelEntities(*ActiveScene, handle, *model,
                                                    MakeUniqueName(metadata.GetDisplayName()));
            if (parent.IsValid())
                root.SetParent(parent, false);
            else if (position)
            {
                auto& transform = root.GetComponent<TransformComponent>();
                transform.Position.x = position->x;
                transform.Position.y = position->y;
            }

            RecordIfEditing(MakeScope<CreateEntityCommand>(*ActiveScene,
                                                           std::format("Instantiate '{}'", root.GetTag()),
                                                           SceneSerializer::SerializeSubtree(root)));
            SelectionContext.Select(root);
        });
    }

    Result<UUID> EditorContext::CreatePrefab(const Entity root, const fs::path& relativePath)
    {
        const Result<UUID> handle = Prefab::Create(root, relativePath);
        if (!handle || !IsEditing())
            return handle;

        nlohmann::json before = SceneSerializer::SerializeSubtree(root);
        Prefab::Link(root, *handle);

        History.Record(MakeScope<ModifyEntitiesCommand>(root.GetScene(),
                                                        std::format("Create Prefab from '{}'", root.GetTag()),
                                                        std::move(before), SceneSerializer::SerializeSubtree(root)));
        return handle;
    }

    void EditorContext::UnpackPrefab(const Entity entity)
    {
        Defer([this, entity]
        {
            if (ActiveScene == nullptr || !entity.HasComponent<PrefabInstanceComponent>()) return;

            const Entity root = Prefab::GetInstanceRoot(entity);
            const Entity target = root.IsValid() ? root : entity;

            nlohmann::json before = SceneSerializer::SerializeSubtree(target);
            Prefab::Unlink(target);

            RecordIfEditing(MakeScope<ModifyEntitiesCommand>(*ActiveScene, std::format("Unpack '{}'", target.GetTag()),
                                                             std::move(before), SceneSerializer::SerializeSubtree(target)));
        });
    }

    void EditorContext::ApplyPrefabOverrides(const Entity entity, const PrefabOverrideScope scope, std::string path)
    {
        Defer([this, entity, scope, path = std::move(path)]
        {
            if (!IsEditing() || ActiveScene == nullptr || !entity.IsValid()) return;

            const auto* link = entity.TryGetComponent<PrefabInstanceComponent>();
            if (link == nullptr) return;

            const UUID prefab = link->Prefab;
            const std::string label = std::format("Apply {} to Prefab", DescribeOverrides(entity, scope, path));

            Result<nlohmann::json> prefabBefore = Prefab::ReadData(prefab);
            if (!prefabBefore)
            {
                APP_ERROR("Cannot apply to the prefab: {}", prefabBefore.error());
                return;
            }

            nlohmann::json sceneBefore = SceneSerializer::Serialize(*ActiveScene);

            if (const Result<void> applied = Prefab::ApplyOverrides(entity, scope, path); !applied)
            {
                APP_ERROR("Cannot apply to the prefab: {}", applied.error());
                return;
            }

            Result<nlohmann::json> prefabAfter = Prefab::ReadData(prefab);
            if (!prefabAfter || *prefabAfter == *prefabBefore) return;

            History.Record(MakeScope<PrefabApplyCommand>(*ActiveScene, prefab, label,
                                                         std::move(*prefabBefore), std::move(*prefabAfter),
                                                         std::move(sceneBefore), SceneSerializer::Serialize(*ActiveScene)));
            DropInvalidSelection();
            APP_INFO("{}", label);
        });
    }

    void EditorContext::RevertPrefabOverrides(const Entity entity, const PrefabOverrideScope scope, std::string path)
    {
        Defer([this, entity, scope, path = std::move(path)]
        {
            if (!IsEditing() || ActiveScene == nullptr || !entity.IsValid()) return;

            const std::string label = std::format("Revert {}", DescribeOverrides(entity, scope, path));
            nlohmann::json before = SceneSerializer::Serialize(*ActiveScene);

            if (const Result<void> reverted = Prefab::RevertOverrides(entity, scope, path); !reverted)
            {
                APP_ERROR("Cannot revert: {}", reverted.error());
                return;
            }

            History.Record(MakeScope<SceneSnapshotCommand>(*ActiveScene, label, std::move(before),
                                                           SceneSerializer::Serialize(*ActiveScene)));
            DropInvalidSelection();
        });
    }

    bool EditorContext::Undo()
    {
        if (!IsEditing())
            return false;

        const bool undone = History.Undo();
        DropInvalidSelection();
        return undone;
    }

    bool EditorContext::Redo()
    {
        if (!IsEditing())
            return false;

        const bool redone = History.Redo();
        DropInvalidSelection();
        return redone;
    }

    void EditorContext::Defer(std::function<void()> action)
    {
        m_Deferred.push_back(std::move(action));
    }

    void EditorContext::FlushDeferred()
    {
        const std::vector<std::function<void()>> actions = std::exchange(m_Deferred, {});
        for (const auto& action : actions)
            action();
    }

    std::string EditorContext::MakeUniqueName(const std::string& name) const
    {
        std::string_view base = name;

        if (base.ends_with(')'))
        {
            if (const usize open = base.rfind(" ("); open != std::string_view::npos)
            {
                const std::string_view digits = base.substr(open + 2, base.size() - open - 3);
                const auto isDigit = [](const char c) { return std::isdigit(static_cast<u8>(c)) != 0; };
                if (!digits.empty() && std::ranges::all_of(digits, isDigit))
                    base = base.substr(0, open);
            }
        }

        std::unordered_set<std::string> taken;
        ActiveScene->Each<TagComponent>([&taken](const Entity, const TagComponent& tag) { taken.insert(tag.Tag); });

        if (!taken.contains(std::string(base)))
            return std::string(base);

        for (i32 index = 1;; ++index)
        {
            std::string candidate = std::format("{} ({})", base, index);
            if (!taken.contains(candidate))
                return candidate;
        }
    }

    void EditorContext::RecordIfEditing(Scope<EditorCommand> command)
    {
        if (IsEditing())
            History.Record(std::move(command));
    }

    void EditorContext::DropInvalidSelection()
    {
        SelectionContext.RemoveEntitiesIf([](const Entity entity) { return !entity.IsValid(); });
    }

    Scope<EditorCommand> EditorContext::MoveNow(const Entity entity, const Entity newParent, const i32 index)
    {
        if (!entity.IsValid()) return nullptr;
        if (newParent.IsValid() && (newParent == entity || newParent.IsDescendantOf(entity))) return nullptr;

        const Entity oldParent = ActiveScene->GetParent(entity);
        const i32 oldIndex = ActiveScene->GetSiblingIndex(entity);

        i32 newIndex = index;
        if (newIndex >= 0 && oldParent == newParent && oldIndex < newIndex)
            --newIndex;

        if (oldParent == newParent)
        {
            const auto siblingCount = static_cast<i32>(newParent.IsValid()
                                                     ? newParent.GetChildren().size()
                                                     : ActiveScene->GetRootEntities().size());
            const i32 finalIndex = newIndex < 0 ? siblingCount - 1 : std::min(newIndex, siblingCount - 1);
            if (finalIndex == oldIndex) return nullptr;
        }

        const TransformComponent before = entity.GetComponent<TransformComponent>();
        const UUID oldParentId = oldParent.IsValid() ? oldParent.GetUUID() : UUID(0);
        const UUID newParentId = newParent.IsValid() ? newParent.GetUUID() : UUID(0);

        entity.SetParent(newParent, true, newIndex);

        const TransformComponent after = entity.GetComponent<TransformComponent>();

        std::string label;
        if (oldParent != newParent)
        {
            label = newParent.IsValid()
                  ? std::format("Move '{}' into '{}'", entity.GetTag(), newParent.GetTag())
                  : std::format("Unparent '{}'", entity.GetTag());
        } else
            label = std::format("Reorder '{}'", entity.GetTag());

        return MakeScope<SetParentCommand>(*ActiveScene, entity.GetUUID(), label,
                                           oldParentId, oldIndex, before,
                                           newParentId, newIndex, after);
    }
}
