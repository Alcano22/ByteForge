#include "ByteScript/Lexer.h"

#include <format>
#include <utility>

namespace ByteScript
{
    namespace
    {
        bool IsDigit(const char c) { return c >= '0' && c <= '9'; }
        bool IsBinaryDigit(const char c) { return c == '0' || c == '1'; }

        bool IsHexDigit(const char c)
        {
            return IsDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        }

        bool IsIdentifierStart(const char c)
        {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
        }

        bool IsIdentifierChar(const char c) { return IsIdentifierStart(c) || IsDigit(c); }

        bool StartsWithWord(const std::string_view text, const std::string_view word)
        {
            if (!text.starts_with(word))
                return false;

            return text.size() == word.size() || !IsIdentifierChar(text[word.size()]);
        }

        bool ContinuesStatement(const TokenKind kind)
        {
            switch (kind)
            {
                case TokenKind::LeftParen:
                case TokenKind::LeftBracket:
                case TokenKind::LeftBrace:
                case TokenKind::Comma:
                case TokenKind::Dot:
                case TokenKind::DotDot:
                case TokenKind::DotDotEqual:
                case TokenKind::Colon:
                case TokenKind::Arrow:
                case TokenKind::FatArrow:
                case TokenKind::QuestionDot:
                case TokenKind::QuestionQuestion:
                case TokenKind::Plus:
                case TokenKind::Minus:
                case TokenKind::Star:
                case TokenKind::Slash:
                case TokenKind::Percent:
                case TokenKind::Assign:
                case TokenKind::PlusAssign:
                case TokenKind::MinusAssign:
                case TokenKind::StarAssign:
                case TokenKind::SlashAssign:
                case TokenKind::PercentAssign:
                case TokenKind::EqualEqual:
                case TokenKind::BangEqual:
                case TokenKind::Less:
                case TokenKind::LessEqual:
                case TokenKind::GreaterEqual:
                case TokenKind::AmpAmp:
                case TokenKind::PipePipe:
                case TokenKind::Amp:
                case TokenKind::Pipe:
                case TokenKind::Caret:
                case TokenKind::LessLess:
                    return true;
                default:
                    return false;
            }
        }
    }

    Lexer::Lexer(const std::string_view source, DiagnosticBag& diagnostics)
        : m_Source(source), m_Diagnostics(diagnostics) {}

    std::vector<Token> Lexer::Tokenize()
    {
        while (!IsAtEnd())
            ScanToken();

        m_Tokens.push_back({ TokenKind::Eof, CurrentLocation(), 0, {} });
        return std::move(m_Tokens);
    }

    char Lexer::Peek(const usize offset) const
    {
        const usize index = m_Position + offset;
        return index < m_Source.size() ? m_Source[index] : '\0';
    }

    SourceLocation Lexer::CurrentLocation() const
    {
        return { static_cast<u32>(m_Position), m_Line, m_Column };
    }

    char Lexer::Advance()
    {
        const char c = m_Source[m_Position++];
        if (c == '\n')
        {
            m_Line++;
            m_Column = 1;
        }
        else
            m_Column++;

        return c;
    }

    bool Lexer::Match(const char expected)
    {
        if (Peek() != expected)
            return false;

        Advance();
        return true;
    }

    void Lexer::PopBracket(const char open)
    {
        if (open == '{')
        {
            usize depth = m_Brackets.size();
            while (depth > 0 && m_Brackets[depth - 1] != '{')
                depth--;

            if (depth > 0)
                m_Brackets.resize(depth - 1);

            return;
        }

        if (!m_Brackets.empty() && m_Brackets.back() == open)
            m_Brackets.pop_back();
    }

    void Lexer::AddToken(const TokenKind kind, const SourceLocation start)
    {
        const usize length = m_Position - start.Offset;
        m_Tokens.push_back({ kind, start, static_cast<u32>(length), m_Source.substr(start.Offset, length) });
    }

    void Lexer::ScanToken()
    {
        const SourceLocation start = CurrentLocation();
        const char c = Advance();

        switch (c)
        {
            case ' ':
            case '\t':
            case '\r':
                return;
            case '\n':
                ScanNewline(start);
                return;

            case '(':
                m_Brackets.push_back('(');
                AddToken(TokenKind::LeftParen, start);
                return;
            case ')':
                PopBracket('(');
                AddToken(TokenKind::RightParen, start);
                return;
            case '[':
                m_Brackets.push_back('[');
                AddToken(TokenKind::LeftBracket, start);
                return;
            case ']':
                PopBracket('[');
                AddToken(TokenKind::RightBracket, start);
                return;
            case '{':
                m_Brackets.push_back('{');
                AddToken(TokenKind::LeftBrace, start);
                return;
            case '}':
                PopBracket('{');
                AddToken(TokenKind::RightBrace, start);
                return;

            case ',': AddToken(TokenKind::Comma, start); return;
            case ':': AddToken(TokenKind::Colon, start); return;
            case '@': AddToken(TokenKind::At,    start); return;
            case '^': AddToken(TokenKind::Caret, start); return;
            case '~': AddToken(TokenKind::Tilde, start); return;

            case '.':
                if (Match('.'))
                    AddToken(Match('=') ? TokenKind::DotDotEqual : TokenKind::DotDot, start);
                else
                    AddToken(TokenKind::Dot, start);
                return;

            case '?':
                if (Match('.'))
                    AddToken(TokenKind::QuestionDot, start);
                else
                    AddToken(Match('?') ? TokenKind::QuestionQuestion : TokenKind::Question, start);
                return;

            case '+': AddToken(Match('=') ? TokenKind::PlusAssign    : TokenKind::Plus,    start); return;
            case '*': AddToken(Match('=') ? TokenKind::StarAssign    : TokenKind::Star,    start); return;
            case '%': AddToken(Match('=') ? TokenKind::PercentAssign : TokenKind::Percent, start); return;
            case '!': AddToken(Match('=') ? TokenKind::BangEqual     : TokenKind::Bang,    start); return;
            case '>': AddToken(Match('=') ? TokenKind::GreaterEqual  : TokenKind::Greater, start); return;
            case '&': AddToken(Match('&') ? TokenKind::AmpAmp        : TokenKind::Amp,     start); return;
            case '|': AddToken(Match('|') ? TokenKind::PipePipe      : TokenKind::Pipe,    start); return;

            case '-':
                if (Match('>'))
                    AddToken(TokenKind::Arrow, start);
                else
                    AddToken(Match('=') ? TokenKind::MinusAssign : TokenKind::Minus, start);
                return;

            case '=':
                if (Match('>'))
                    AddToken(TokenKind::FatArrow, start);
                else
                    AddToken(Match('=') ? TokenKind::EqualEqual : TokenKind::Assign, start);
                return;

            case '<':
                if (Match('<'))
                    AddToken(TokenKind::LessLess, start);
                else
                    AddToken(Match('=') ? TokenKind::LessEqual : TokenKind::Less, start);
                return;

            case '/':
                if (Match('/'))
                    SkipLineComment();
                else if (Match('*'))
                    SkipBlockComment(start);
                else
                    AddToken(Match('=') ? TokenKind::SlashAssign : TokenKind::Slash, start);
                return;

            case '"':
                ScanString(start);
                return;

            case ';':
                m_Diagnostics.Error(start, 1, "Semicolons are not used in ByteScript, a statement ends at the end of the line");
                return;

            default:
                if (IsDigit(c))
                    ScanNumber(start);
                else if (IsIdentifierStart(c))
                    ScanIdentifier(start);
                else
                    m_Diagnostics.Error(start, 1, std::format("Unexpected character '{}'", c));
                return;
        }
    }

    void Lexer::ScanNewline(const SourceLocation start)
    {
        if (!m_Brackets.empty() && m_Brackets.back() != '{') return;
        if (m_Tokens.empty()) return;

        const TokenKind previous = m_Tokens.back().Kind;
        if (previous == TokenKind::Newline || ContinuesStatement(previous)) return;
        if (NextLineContinues()) return;

        AddToken(TokenKind::Newline, start);
    }

    bool Lexer::NextLineContinues() const
    {
        usize i = m_Position;
        while (i < m_Source.size())
        {
            const char c = m_Source[i];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                i++;
            else if (c == '/' && i + 1 < m_Source.size() && m_Source[i + 1] == '/')
            {
                while (i < m_Source.size() && m_Source[i] != '\n')
                    i++;
            } else if (c == '/' && i + 1 < m_Source.size() && m_Source[i + 1] == '*')
            {
                const usize end = m_Source.find("*/", i + 2);
                i = end == std::string_view::npos ? m_Source.size() : end + 2;
            } else
                break;
        }

        if (i >= m_Source.size())
            return false;

        const char c = m_Source[i];
        if (c == '.')
            return i + 1 >= m_Source.size() || m_Source[i + 1] != '.';

        if (c == '?')
            return i + 1 < m_Source.size() && m_Source[i + 1] == '.';

        return StartsWithWord(m_Source.substr(i), "else");
    }

    void Lexer::ScanIdentifier(const SourceLocation start)
    {
        while (IsIdentifierChar(Peek()))
            Advance();

        const std::string_view text = m_Source.substr(start.Offset, m_Position - start.Offset);
        AddToken(LookupKeyword(text), start);
    }

    void Lexer::ScanDigits(bool (*isDigit)(const char))
    {
        while (isDigit(Peek()) || Peek() == '_')
            Advance();
    }

    void Lexer::ScanNumber(const SourceLocation start)
    {
        const char first = m_Source[start.Offset];
        const char prefix = Peek();
        TokenKind kind = TokenKind::Integer;

        if (first == '0' && (prefix == 'x' || prefix == 'X' || prefix == 'b' || prefix == 'B'))
        {
            const bool hex = prefix == 'x' || prefix == 'X';
            Advance();

            const usize digitsStart = m_Position;
            ScanDigits(hex ? IsHexDigit : IsBinaryDigit);

            if (m_Position == digitsStart)
                m_Diagnostics.Error(start, 2, hex ? "Expected hexadecimal digits after '0x'" : "Expected binary digits after '0b'");
        } else
        {
            ScanDigits(IsDigit);

            if (Peek() == '.' && IsDigit(Peek(1)))
            {
                kind = TokenKind::Float;
                Advance();
                ScanDigits(IsDigit);
            }

            const bool hasSign = Peek(1) == '+' || Peek(1) == '-';
            if ((Peek() == 'e' || Peek() == 'E') && (IsDigit(Peek(1)) || (hasSign && IsDigit(Peek(2)))))
            {
                kind = TokenKind::Float;
                Advance();
                if (hasSign)
                    Advance();
                ScanDigits(IsDigit);
            }
        }

        if (IsIdentifierStart(Peek()))
        {
            m_Diagnostics.Error(CurrentLocation(), 1, "Invalid suffix on number literal");
            while (IsIdentifierChar(Peek()))
                Advance();
        }

        AddToken(kind, start);
    }

    void Lexer::ScanString(const SourceLocation start)
    {
        while (!IsAtEnd() && Peek() != '"' && Peek() != '\n')
        {
            if (Peek() == '\\' && Peek(1) != '\n' && Peek(1) != '\0')
                Advance();

            Advance();
        }

        if (IsAtEnd() || Peek() == '\n')
        {
            m_Diagnostics.Error(start, static_cast<u32>(m_Position - start.Offset), "Unterminated string literal");
            AddToken(TokenKind::String, start);
            return;
        }

        Advance();
        AddToken(TokenKind::String, start);
    }

    void Lexer::SkipLineComment()
    {
        while (!IsAtEnd() && Peek() != '\n')
            Advance();
    }

    void Lexer::SkipBlockComment(const SourceLocation start)
    {
        while (!IsAtEnd() && !(Peek() == '*' && Peek(1) == '/'))
            Advance();

        if (IsAtEnd())
        {
            m_Diagnostics.Error(start, 2, "Unterminated block comment");
            return;
        }

        Advance();
        Advance();
    }
}
