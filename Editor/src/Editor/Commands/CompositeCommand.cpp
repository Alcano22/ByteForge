#include "Editor/Commands/CompositeCommand.h"

#include <Engine/Core/Error.h>

#include <ranges>
#include <utility>

namespace ByteForge
{
    CompositeCommand::CompositeCommand(std::string name, std::vector<Scope<EditorCommand>> commands)
        : m_Name(std::move(name)), m_Commands(std::move(commands))
    {
        if (m_Commands.empty())
            throw LogicError("CompositeCommand: at least one command is required");
    }

    void CompositeCommand::Execute()
    {
        for (const Scope<EditorCommand>& command : m_Commands)
            command->Execute();
    }

    void CompositeCommand::Undo()
    {
        for (const Scope<EditorCommand>& command : std::views::reverse(m_Commands))
            command->Undo();
    }

    Scope<EditorCommand> MakeBatchCommand(std::string name, std::vector<Scope<EditorCommand> > commands)
    {
        if (commands.size() == 1)
            return std::move(commands.front());

        return MakeScope<CompositeCommand>(std::move(name), std::move(commands));
    }
}
