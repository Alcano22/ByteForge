#include "Scripting/Visual/GraphScriptInstance.h"

#include "Engine/Scripting/API/ScriptAPI.h"
#include "Engine/Scripting/Visual/GraphDebugger.h"

#include <algorithm>
#include <exception>
#include <format>
#include <utility>
#include <vector>

namespace ByteForge
{
    namespace
    {
        constexpr usize MaxInstructionsPerRun = 100000;

        GraphEvent ToGraphEvent(const ContactEvent event)
        {
            switch (event)
            {
                case ContactEvent::SensorEnter:    return GraphEvent::OnSensorEnter;
                case ContactEvent::SensorExit:     return GraphEvent::OnSensorExit;
                case ContactEvent::CollisionEnter: return GraphEvent::OnCollisionEnter;
                case ContactEvent::CollisionExit:  return GraphEvent::OnCollisionExit;
                case ContactEvent::ControllerHit:  return GraphEvent::OnControllerHit;
            }
            return GraphEvent::OnCollisionExit;
        }
    }

    GraphScriptInstance::GraphScriptInstance(Ref<const GraphProgram> program, const Entity entity)
        : m_Program(std::move(program)), m_Scene(&entity.GetScene()), m_Entity(entity.GetUUID()),
          m_Slots(m_Program->InitialSlots), m_DelayRunning(m_Program->DelayCount, false)
    {
        m_Slots[GraphProgram::SelfSlot] = EntityRef{ entity.GetUUID() };
    }

    void GraphScriptInstance::OnCreate() { Fire(GraphEvent::OnCreate, std::nullopt); }

    void GraphScriptInstance::OnDestroy()
    {
        m_Delays.clear();
        Fire(GraphEvent::OnDestroy, std::nullopt);
    }

    void GraphScriptInstance::OnEnable()
    {
        m_Enabled = true;
        Fire(GraphEvent::OnEnable, std::nullopt);
    }

    void GraphScriptInstance::OnDisable()
    {
        m_Enabled = false;
        CancelDelays();
        Fire(GraphEvent::OnDisable, std::nullopt);
        CancelDelays();
    }

    void GraphScriptInstance::OnUpdate(const Timestep ts)
    {
        Fire(GraphEvent::OnUpdate, ts.GetSeconds());
        AdvanceDelays(ts.GetSeconds());
    }

    void GraphScriptInstance::OnFixedUpdate(const Timestep ts) { Fire(GraphEvent::OnFixedUpdate, ts.GetSeconds()); }

    void GraphScriptInstance::OnContact(const ContactEvent event, const Entity other)
    {
        Fire(ToGraphEvent(event), EntityRef{ other.GetUUID() });
    }

    void GraphScriptInstance::OnUIEvent(const UIEvent event)
    {
        switch (event)
        {
            case UIEvent::Click: Fire(GraphEvent::OnClick, std::nullopt); break;
        }
    }

    bool GraphScriptInstance::CallFunction(const std::string_view name)
    {
        const auto it = m_Program->Functions.find(name);
        if (it == m_Program->Functions.end())
            return false;

        Run(it->second);
        return true;
    }

    std::optional<ScriptValue> GraphScriptInstance::GetField(const std::string_view name) const
    {
        const auto it = m_Program->VariableSlots.find(name);
        if (it == m_Program->VariableSlots.end())
            return std::nullopt;

        return m_Slots[it->second];
    }

    bool GraphScriptInstance::SetField(const std::string_view name, const ScriptValue& value)
    {
        const auto it = m_Program->VariableSlots.find(name);
        if (it == m_Program->VariableSlots.end())
            return false;

        ScriptValue& slot = m_Slots[it->second];
        if (PinType::Of(slot) != PinType::Of(value))
            return false;

        slot = value;
        return true;
    }

    std::optional<ScriptValue> GraphScriptInstance::GetPinValue(const UUID node, const std::string_view pin) const
    {
        const auto it = m_Program->PinSlots.find({ static_cast<u64>(node), std::string(pin) });
        if (it == m_Program->PinSlots.end())
            return std::nullopt;

        return m_Slots[it->second];
    }

    void GraphScriptInstance::Fire(const GraphEvent event, std::optional<ScriptValue> payload)
    {
        const std::optional<GraphEntry>& entry = m_Program->Events[static_cast<usize>(event)];
        if (!entry) return;

        if (payload && entry->PayloadSlot != NoSlot)
            m_Slots[entry->PayloadSlot] = std::move(*payload);

        Run(entry->Instruction);
    }

    void GraphScriptInstance::Run(u32 instruction)
    {
        const GraphProgram& program = *m_Program;
        const ScriptCallContext context{ .ActiveScene = m_Scene };

        std::vector<u32> returns;
        const bool traced = GraphDebugger::IsWatched(program.Graph);
        u32 label = 0;

        for (usize budget = MaxInstructionsPerRun; budget > 0; --budget)
        {
            if (instruction >= program.Code.size())
            {
                ReportError(label, "The graph jumped outside its code");
                throw ScriptError("The graph jumped outside its code");
            }

            const GraphInstruction& current = program.Code[instruction++];
            label = current.Label;

            try
            {
                switch (current.Op)
                {
                    case GraphOp::Call:
                    {
                        std::vector<ScriptValue> arguments;
                        arguments.reserve(current.C);
                        for (u32 i = 0; i < current.C; ++i)
                            arguments.push_back(m_Slots[program.Arguments[current.B + i]]);

                        std::optional<ScriptValue> result = ScriptAPI::Get().GetFunction(current.A).Invoke(context, arguments);
                        if (result && current.D != NoSlot)
                            m_Slots[current.D] = std::move(*result);
                        break;
                    }
                    case GraphOp::Copy:
                        m_Slots[current.B] = m_Slots[current.A];
                        break;
                    case GraphOp::IntToFloat:
                        m_Slots[current.B] = static_cast<f32>(std::get<i32>(m_Slots[current.A]));
                        break;
                    case GraphOp::Jump:
                        instruction = current.A;
                        break;
                    case GraphOp::JumpIfFalse:
                        if (!std::get<bool>(m_Slots[current.A]))
                            instruction = current.B;
                        break;
                    case GraphOp::Trace:
                        if (traced)
                            GraphDebugger::OnLinkTaken(program.Graph, program.TracedLinks[current.A]);
                        break;
                    case GraphOp::Delay:
                        StartDelay(current.A, std::get<f32>(m_Slots[current.B]), instruction);
                        [[fallthrough]];
                    case GraphOp::Return:
                        if (returns.empty()) return;

                        instruction = returns.back();
                        returns.pop_back();
                        break;
                    case GraphOp::Gosub:
                        returns.push_back(instruction);
                        instruction = current.A;
                        break;
                    case GraphOp::JumpIfGreaterInt:
                        if (std::get<i32>(m_Slots[current.A]) > std::get<i32>(m_Slots[current.B]))
                            instruction = current.C;
                        break;
                    case GraphOp::IncrementInt:
                        ++std::get<i32>(m_Slots[current.A]);
                        break;
                }
            } catch (const std::exception& e)
            {
                ReportError(current.Label, e.what());
                throw ScriptError("{} (in '{}')", e.what(), program.Labels[current.Label].Title);
            }
        }

        constexpr const char* tooManySteps = "The graph ran too many steps at once; is there an exec loop without a Delay?";
        ReportError(label, tooManySteps);
        throw ScriptError("{} (in '{}')", tooManySteps, program.Labels[label].Title);
    }

    void GraphScriptInstance::ReportError(const u32 label, std::string message) const
    {
        GraphDebugger::OnError(m_Program->Graph, GraphRuntimeError{
            .Node    = m_Program->Labels[label].Node,
            .Entity  = m_Entity,
            .Message = std::move(message)
        });
    }

    void GraphScriptInstance::StartDelay(const u32 id, const f32 duration, const u32 resume)
    {
        if (m_DelayRunning[id]) return;

        m_DelayRunning[id] = true;
        m_Delays.push_back({ id, std::max(duration, 0.0f), resume });
    }

    void GraphScriptInstance::AdvanceDelays(const f32 deltaTime)
    {
        std::vector<PendingDelay> finished;
        for (PendingDelay& delay : m_Delays)
        {
            delay.Remaining -= deltaTime;
            if (delay.Remaining <= 0.0f)
                finished.push_back(delay);
        }

        std::erase_if(m_Delays, [](const PendingDelay& delay) { return delay.Remaining <= 0.0f; });

        for (const PendingDelay& delay : finished)
            m_DelayRunning[delay.Id] = false;

        std::exception_ptr firstError;
        for (const PendingDelay& delay : finished)
        {
            if (!m_Enabled) break;

            try
            {
                Run(delay.Resume);
            } catch (...)
            {
                if (!firstError)
                    firstError = std::current_exception();
            }
        }

        if (firstError)
            std::rethrow_exception(firstError);
    }

    void GraphScriptInstance::CancelDelays()
    {
        m_Delays.clear();
        m_DelayRunning.assign(m_DelayRunning.size(), false);
    }
}
