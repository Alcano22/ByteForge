#pragma once

#include "ByteScript/SourceLocation.h"
#include "ByteScript/Core/Types.h"

#include <string>
#include <string_view>
#include <vector>

namespace ByteScript
{
    enum class Severity : u8
    {
        Note,
        Warning,
        Error
    };

    struct Diagnostic
    {
        Severity Level = Severity::Error;
        SourceLocation Location;
        u32 Length = 1;
        std::string Message;
    };

    class DiagnosticBag
    {
    public:
        void Report(Severity level, SourceLocation location, u32 length, std::string message);
        void Error(SourceLocation location, u32 length, std::string message);
        void Warning(SourceLocation location, u32 length, std::string message);

        [[nodiscard]] bool HasErrors() const { return m_ErrorCount > 0; }
        [[nodiscard]] usize ErrorCount() const { return m_ErrorCount; }
        [[nodiscard]] const std::vector<Diagnostic>& All() const { return m_Diagnostics; }

        [[nodiscard]] static std::string Format(const Diagnostic& diagnostic, std::string_view fileName);

    private:
        std::vector<Diagnostic> m_Diagnostics;
        usize m_ErrorCount = 0;
    };
}
