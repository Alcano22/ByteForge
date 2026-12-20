#include "Editor/Inspectors/ScriptEventField.h"
#include "Editor/EditorWidgets.h"

#include <Engine/Scene/Components.h>
#include <Engine/Scene/Entity.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scripting/ScriptEngine.h>
#include <Engine/Scripting/ScriptEvent.h>

#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <vector>

namespace ByteForge::EditorUI
{
    namespace
    {
        constexpr f32 TargetWidthRatio = 0.4f;

        bool HasScript(const Entity target, const std::string& className)
        {
            const auto* component = target.TryGetComponent<ScriptComponent>();
            return component != nullptr &&
                   std::ranges::find(component->Scripts, className, &ScriptEntry::ClassName) != component->Scripts.end();
        }

        bool CanCall(const Entity target, const ScriptEventCall& call)
        {
            if (!HasScript(target, call.Script))
                return false;

            const std::vector<std::string> functions = ScriptEngine::Get().GetFunctions(call.Script);
            return std::ranges::find(functions, call.Function) != functions.end();
        }

        std::string FunctionLabel(const ScriptEventCall& call)
        {
            return std::format("{}.{}", ScriptEngine::Get().GetDisplayName(call.Script), call.Function);
        }

        bool DrawFunctionOptions(const Entity target, ScriptEventCall& call)
        {
            bool changed = false;

            const bool none = call.Function.empty();
            if (ImGui::Selectable("No Function", none) && !none)
            {
                call.Script.clear();
                call.Function.clear();
                changed = true;
            }

            const auto* component = target.TryGetComponent<ScriptComponent>();
            if (component == nullptr || component->Scripts.empty())
            {
                ImGui::TextDisabled("'%s' has no scripts", target.GetTag().c_str());
                return changed;
            }

            std::vector<std::string> shown;
            for (const ScriptEntry& script : component->Scripts)
            {
                const std::string& className = script.ClassName;
                if (className.empty() || std::ranges::find(shown, className) != shown.end()) continue;
                shown.push_back(className);

                ImGui::PushID(className.c_str());
                ImGui::SeparatorText(ScriptEngine::Get().GetDisplayName(className).c_str());

                const std::vector<std::string> functions = ScriptEngine::Get().GetFunctions(className);
                if (functions.empty())
                    ImGui::TextDisabled("No public functions without parameters");

                for (const std::string& function : functions)
                {
                    const bool selected = call.Script == className && call.Function == function;
                    if (ImGui::Selectable(function.c_str(), selected) && !selected)
                    {
                        call.Script = className;
                        call.Function = function;
                        changed = true;
                    }

                    if (selected)
                        ImGui::SetItemDefaultFocus();
                }
                ImGui::PopID();
            }

            return changed;
        }

        bool FunctionCombo(const char* id, const Entity target, ScriptEventCall& call)
        {
            const bool empty = call.Function.empty();
            const bool missing = !empty && target.IsValid() && !CanCall(target, call);

            std::string preview = "No Function";
            if (!empty)
                preview = missing ? std::format("Missing: {}", FunctionLabel(call)) : FunctionLabel(call);

            ImGui::BeginDisabled(!target.IsValid());

            bool open = false;
            {
                const ScopedStyleColor missingColor(ImGuiCol_Text, ErrorColor, missing);
                open = ImGui::BeginCombo(id, preview.c_str());
            }

            bool changed = false;
            if (open)
            {
                changed = DrawFunctionOptions(target, call);
                ImGui::EndCombo();
            } else if (missing)
                ImGui::SetItemTooltip("The script was removed, or the function was renamed or deleted");

            ImGui::EndDisabled();
            return changed;
        }

        struct CallResult
        {
            bool Changed = false;
            bool Removed = false;
        };

        CallResult DrawCall(ScriptEventCall& call, Scene& scene)
        {
            CallResult result;

            const f32 spacing = ImGui::GetStyle().ItemInnerSpacing.x;
            const f32 buttonWidth = ImGui::GetFrameHeight();
            const f32 width = std::max(ImGui::GetContentRegionAvail().x - buttonWidth - spacing * 2.0f, 2.0f);
            const f32 targetWidth = width * TargetWidthRatio;

            ImGui::SetNextItemWidth(targetWidth);
            if (EntityReferenceField("##target", call.Target, scene))
            {
                result.Changed = true;

                const Entity target = scene.FindEntityByUUID(call.Target.Id);
                if (!target.IsValid() || !CanCall(target, call))
                {
                    call.Script.clear();
                    call.Function.clear();
                }
            }

            ImGui::SameLine(0.0f, spacing);
            ImGui::SetNextItemWidth(width - targetWidth);
            const Entity target = call.Target.IsSet() ? scene.FindEntityByUUID(call.Target.Id) : Entity{};
            result.Changed |= FunctionCombo("##function", target, call);

            ImGui::SameLine(0.0f, spacing);
            result.Removed = ImGui::Button("x", ImVec2(buttonWidth, 0.0f));
            ImGui::SetItemTooltip("Remove this call");

            return result;
        }

        std::optional<UUID> AcceptEntityDrop()
        {
            if (!ImGui::BeginDragDropTarget())
                return std::nullopt;

            std::optional<UUID> dropped;
            const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(EntityPayloadType);
            if (payload != nullptr && payload->DataSize == static_cast<i32>(sizeof(u64)))
            {
                u64 id = 0;
                std::memcpy(&id, payload->Data, sizeof(id));
                dropped = UUID(id);
            }

            ImGui::EndDragDropTarget();
            return dropped;
        }
    }

    bool ScriptEventField(const char* label, ScriptEvent& event, Scene& scene)
    {
        bool changed = false;
        ImGui::PushID(label);

        const f32 buttonWidth = ImGui::GetFrameHeight();
        const f32 buttonX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - buttonWidth;

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(buttonX);
        if (ImGui::Button("+", ImVec2(buttonWidth, 0.0f)))
        {
            event.Calls.emplace_back();
            changed = true;
        }
        ImGui::SetItemTooltip("Add a call");

        if (ImGui::BeginChild("##calls", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY))
        {
            if (event.Calls.empty())
                ImGui::TextDisabled("Drop an entity here or press +");

            std::optional<usize> removed;
            for (usize i = 0; i < event.Calls.size(); ++i)
            {
                ImGui::PushID(static_cast<i32>(i));
                const CallResult result = DrawCall(event.Calls[i], scene);
                ImGui::PopID();

                changed |= result.Changed;
                if (result.Removed)
                    removed = i;
            }

            if (removed)
            {
                event.Calls.erase(event.Calls.begin() + static_cast<isize>(*removed));
                changed = true;
            }
        }
        ImGui::EndChild();

        if (const std::optional<UUID> entity = AcceptEntityDrop())
        {
            event.Calls.emplace_back().Target.Id = *entity;
            changed = true;
        }

        ImGui::PopID();
        return changed;
    }
}
