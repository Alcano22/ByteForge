#pragma once

#include "ByteScript/Core/Types.h"
#include "ByteScript/Diagnostics.h"
#include "ByteScript/SourceLocation.h"
#include "ByteScript/Token.h"

#include <string_view>
#include <vector>

namespace ByteScript
{
    class Lexer
    {
    public:
        Lexer(std::string_view source, DiagnosticBag& diagnostics);

        [[nodiscard]] std::vector<Token> Tokenize();

    private:
        [[nodiscard]] bool IsAtEnd() const { return m_Position >= m_Source.size(); }
        [[nodiscard]] char Peek(usize offset = 0) const;
        [[nodiscard]] SourceLocation CurrentLocation() const;
        char Advance();
        bool Match(char expected);
        void PopBracket(char open);

        void ScanToken();
        void ScanNewline(SourceLocation start);
        void ScanIdentifier(SourceLocation start);
        void ScanNumber(SourceLocation start);
        void ScanDigits(bool (*isDigit)(char));
        void ScanString(SourceLocation start);
        void SkipLineComment();
        void SkipBlockComment(SourceLocation start);

        [[nodiscard]] bool NextLineContinues() const;
        void AddToken(TokenKind kind, SourceLocation start);

    private:
        std::string_view m_Source;
        DiagnosticBag& m_Diagnostics;
        std::vector<Token> m_Tokens;
        std::vector<char> m_Brackets;
        usize m_Position = 0;
        u32 m_Line = 1;
        u32 m_Column = 1;
    };
}
