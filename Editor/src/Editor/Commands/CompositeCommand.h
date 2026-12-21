#pragma once

#include "Editor/Commands/EditorCommand.h"

#include <Engine/Core/Core.h>

#include <string>
#include <vector>

namespace ByteForge
{
    class CompositeCommand final : public EditorCommand
    {
    public:
        CompositeCommand(std::string name, std::vector<Scope<EditorCommand>> commands);

        void Execute() override;
        void Undo() override;
        [[nodiscard]] std::string GetName() const override { return m_Name; }

    private:
        std::string m_Name;
        std::vector<Scope<EditorCommand>> m_Commands;
    };

    [[nodiscard]] Scope<EditorCommand> MakeBatchCommand(std::string name, std::vector<Scope<EditorCommand>> commands);
}
