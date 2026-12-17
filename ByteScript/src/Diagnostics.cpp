#include "ByteScript/Diagnostics.h"

#include <format>
#include <utility>

namespace ByteScript
{
    namespace
    {
        std::string_view SeverityName(const Severity level)
        {
            switch (level)
            {
                case Severity::Note:    return "note";
                case Severity::Warning: return "warning";
                case Severity::Error:   return "error";
            }

            return "error";
        }
    }

    void DiagnosticBag::Report(const Severity level, const SourceLocation location,
                               const u32 length, std::string message)
    {
        if (level == Severity::Error)
            m_ErrorCount++;

        m_Diagnostics.push_back({ level, location, length, std::move(message) });
    }

    void DiagnosticBag::Error(const SourceLocation location, const u32 length, std::string message)
    {
        Report(Severity::Error, location, length, std::move(message));
    }

    void DiagnosticBag::Warning(const SourceLocation location, const u32 length, std::string message)
    {
        Report(Severity::Warning, location, length, std::move(message));
    }

    std::string DiagnosticBag::Format(const Diagnostic& diagnostic, const std::string_view fileName)
    {
        return std::format("{}:{}:{}: {}: {}",
                           fileName, diagnostic.Location.Line, diagnostic.Location.Column,
                           SeverityName(diagnostic.Level), diagnostic.Message);
    }
}
