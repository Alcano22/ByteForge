#include "Editor/Graph/GraphNodePalette.h"

#include <Engine/Scripting/API/ScriptAPI.h>
#include <Engine/Scripting/Visual/GraphSchema.h>
#include <Engine/Core/StringUtils.h>

#include <imgui.h>
#include <imgui_stdlib.h>
#include <magic_enum/magic_enum.hpp>

#include <algorithm>
#include <cctype>
#include <format>
#include <sstream>
#include <string_view>
#include <utility>
#include <tuple>

namespace ByteForge
{
    namespace
    {
        constexpr f32 PaletteWidth = 280.0f;
        constexpr f32 ListHeight   = 320.0f;

        bool HasEvent(const ScriptGraph& graph, const GraphEvent event)
        {
            return std::ranges::any_of(graph.GetNodes(), [event](const GraphNode& node)
            {
                const auto* data = std::get_if<EventNode>(&node.Data);
                return data != nullptr && data->Event == event;
            });
        }

        bool CanConnectTo(const NodeSignature& signature, const PaletteContext& context)
        {
            return std::ranges::any_of(signature.Pins, [&](const PinInfo& pin)
            {
                if (pin.Direction == context.Direction)
                    return false;

                return context.Direction == PinDirection::Output ? CanLink(context.Type, pin.Type)
                                                                 : CanLink(pin.Type, context.Type);
            });
        }

        bool Matches(const std::string_view searchText, const std::string& query)
        {
            std::istringstream words(ToLower(query));
            for (std::string word; words >> word;)
            {
                if (searchText.find(word) == std::string_view::npos)
                    return false;
            }
            return true;
        }
    }

    void GraphNodePalette::Open(const ScriptGraph& graph, const UUID scope, const std::optional<PaletteContext> context)
    {
        m_Entries.clear();
        m_Search.clear();
        m_FocusSearch = true;
        m_Hint = context ? std::format("Nodes for a {} {}", DescribePinType(context->Type),
                                       context->Direction == PinDirection::Output ? "output" : "input")
                         : std::string();

        const auto add = [&](NodeData data)
        {
            const NodeSignature signature = DescribeNode(graph, GraphNode{ .Data = data });
            if (signature.Error || (context && !CanConnectTo(signature, *context)))
                return;

            std::string title = std::holds_alternative<GetVariableNode>(data)
                                    ? std::format("Get {}", signature.Title)
                                    : std::holds_alternative<CallFunctionNode>(data)
                                    ? std::format("Call {}", signature.Title)
                                    : signature.Title;
            std::string searchText = ToLower(std::format("{} {}", signature.Category, title));

            m_Entries.push_back({ signature.Category, std::move(title), std::move(searchText), std::move(data) });
        };

        const bool inFunction = scope != UUID(0);

        if (!inFunction)
        {
            for (const GraphEvent event : magic_enum::enum_values<GraphEvent>())
            {
                if (!HasEvent(graph, event))
                    add(EventNode{ event });
            }

            for (const GraphCustomEvent& event : graph.GetEvents())
            {
                if (!HasEventEntry(graph, event.Id))
                    add(CustomEventNode{ event.Id });
            }
        }

        for (const GraphCustomEvent& event : graph.GetEvents())
            add(CallEventNode{ event.Id });

        if (inFunction)
            add(FunctionReturnNode{ scope });

        for (const GraphFunction& function : graph.GetFunctions())
        {
            if (function.Id != scope)
                add(CallFunctionNode{ function.Id });
        }

        add(BranchNode{});
        if (!inFunction)
            add(DelayNode{});
        add(SequenceNode{});
        add(ForLoopNode{});
        add(DoOnceNode{});
        add(FlipFlopNode{});
        add(GateNode{});
        add(SelectNode{});
        add(RerouteNode{});
        add(CommentNode{});

        for (const PinType& type : GetLiteralTypes())
            add(LiteralNode{ .Value = DefaultValueFor(type), .Enum = std::string(type.Enum) });

        for (const GraphVariable& variable : graph.GetVariables())
        {
            if (!IsVisibleIn(variable, scope)) continue;

            add(GetVariableNode{ variable.Id });
            add(SetVariableNode{ variable.Id });
        }

        std::vector<const ScriptFunction*> functions;
        for (const ScriptFunction& function : ScriptAPI::Get().GetFunctions())
        {
            if (!function.Hidden)
                functions.push_back(&function);
        }

        std::ranges::sort(functions, [](const ScriptFunction* a, const ScriptFunction* b)
        {
            return std::tie(a->Category, a->DisplayName) < std::tie(b->Category, b->DisplayName);
        });

        for (const ScriptFunction* function : functions)
            add(CallNode{ function->Id });
    }

    std::optional<NodeData> GraphNodePalette::Draw()
    {
        if (!m_Hint.empty())
            ImGui::TextDisabled("%s", m_Hint.c_str());

        if (m_FocusSearch)
        {
            ImGui::SetKeyboardFocusHere();
            m_FocusSearch = false;
        }

        ImGui::SetNextItemWidth(PaletteWidth);
        const bool submitted = ImGui::InputTextWithHint("##search", "Search nodes...", &m_Search,
                                                        ImGuiInputTextFlags_EnterReturnsTrue);

        std::optional<NodeData> chosen;

        if (m_Entries.empty())
        {
            ImGui::TextDisabled("No matching nodes");
            return chosen;
        }

        if (m_Search.empty())
        {
            for (usize first = 0; first < m_Entries.size();)
            {
                const std::string& category = m_Entries[first].Category;
                usize end = first;
                while (end < m_Entries.size() && m_Entries[end].Category == category)
                    ++end;

                if (ImGui::BeginMenu(category.c_str()))
                {
                    for (usize i = first; i < end; ++i)
                    {
                        ImGui::PushID(&m_Entries[i]);
                        if (ImGui::MenuItem(m_Entries[i].Title.c_str()))
                            chosen = m_Entries[i].Data;
                        ImGui::PopID();
                    }
                    ImGui::EndMenu();
                }

                first = end;
            }

            return chosen;
        }

        const Entry* firstMatch = nullptr;
        ImGui::BeginChild("##entries", ImVec2(PaletteWidth, ListHeight));

        std::string_view category;
        for (const Entry& entry : m_Entries)
        {
            if (!Matches(entry.SearchText, m_Search))
                continue;

            if (firstMatch == nullptr)
                firstMatch = &entry;

            if (entry.Category != category)
            {
                category = entry.Category;
                ImGui::SeparatorText(entry.Category.c_str());
            }

            ImGui::PushID(&entry);
            if (ImGui::Selectable(entry.Title.c_str()))
                chosen = entry.Data;
            ImGui::PopID();
        }

        if (firstMatch == nullptr)
            ImGui::TextDisabled("No matching nodes");

        ImGui::EndChild();

        if (submitted && firstMatch != nullptr && !chosen)
            chosen = firstMatch->Data;

        return chosen;
    }
}
