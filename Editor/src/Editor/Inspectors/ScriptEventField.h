#pragma once

namespace ByteForge
{
    class Scene;
    struct ScriptEvent;
}

namespace ByteForge::EditorUI
{
    bool ScriptEventField(const char* label, ScriptEvent& event, Scene& scene);
}
