#include "Engine/Scripting/ScriptEvent.h"

#include <nlohmann/json.hpp>

#include <utility>

namespace ByteForge
{
    void ScriptEvent::Write(const ScriptEvent& event, nlohmann::json& json)
    {
        json = nlohmann::json::array();
        for (const ScriptEventCall& call : event.Calls)
        {
            json.push_back({
                { "entity",   static_cast<u64>(call.Target.Id) },
                { "script",   call.Script                      },
                { "function", call.Function                    }
            });
        }
    }

    void ScriptEvent::Read(ScriptEvent& event, const nlohmann::json& json)
    {
        event.Calls.clear();
        if (!json.is_array()) return;

        for (const nlohmann::json& entry : json)
        {
            if (!entry.is_object()) continue;

            ScriptEventCall call;
            call.Target.Id = UUID(entry.value("entity", u64{ 0 }));
            call.Script    = entry.value("script", std::string());
            call.Function  = entry.value("function", std::string());
            event.Calls.push_back(std::move(call));
        }
    }
}
