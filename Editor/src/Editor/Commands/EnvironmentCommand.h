#pragma once

#include "Editor/Commands/EditorCommand.h"

#include <Engine/Scene/Scene.h>
#include <Engine/Renderer/Environment.h>

#include <string>
#include <utility>

namespace ByteForge
{
    class EnvironmentCommand final : public EditorCommand
    {
    public:
        EnvironmentCommand(Scene& scene, EnvironmentSettings before, EnvironmentSettings after)
            : m_Scene(scene), m_Before(std::move(before)), m_After(std::move(after)) {}

        void Execute() override { m_Scene.GetEnvironment() = m_After; }
        void Undo() override { m_Scene.GetEnvironment() = m_Before; }
        [[nodiscard]] std::string GetName() const override { return "Change Environment"; }

    private:
        Scene& m_Scene;
        EnvironmentSettings m_Before;
        EnvironmentSettings m_After;
    };
}
