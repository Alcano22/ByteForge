#pragma once

#include <Engine/Core/Window.h>

#include <catch2/catch_test_macros.hpp>

#include <exception>
#include <optional>

namespace ByteForge::Tests
{
    class GpuTestContext
    {
    public:
        GpuTestContext()
        {
            try
            {
                m_Window.emplace(WindowProps{
                    .Title   = "ByteForge GPU test",
                    .Width   = 64,
                    .Height  = 64,
                    .Visible = false
                });
            } catch (const std::exception& e)
            {
                SKIP("No GPU context available: " << e.what());
            }
        }

    private:
        std::optional<Window> m_Window;
    };
}
