#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Scripting/ScriptField.h"

#include <nlohmann/json_fwd.hpp>

#include <string>
#include <vector>

namespace ByteForge
{
    struct ScriptEventCall
    {
        EntityRef Target;
        std::string Script;
        std::string Function;

        [[nodiscard]] bool IsComplete() const { return Target.IsSet() && !Script.empty() && !Function.empty(); }
    };

    struct BYTEFORGE_API ScriptEvent
    {
        std::vector<ScriptEventCall> Calls;

        static void Write(const ScriptEvent& event, nlohmann::json& json);
        static void Read(ScriptEvent& event, const nlohmann::json& json);
    };
}
