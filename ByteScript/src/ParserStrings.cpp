#include "ByteScript/Parser.h"
#include "ByteScript/Lexer.h"

#include <format>
#include <string>
#include <utility>

namespace ByteScript
{
    namespace
    {
        bool DecodeEscape(const char c, char& decoded)
        {
            switch (c)
            {
                case 'n':  decoded = '\n'; return true;
                case 't':  decoded = '\t'; return true;
                case 'r':  decoded = '\r'; return true;
                case '0':  decoded = '\0'; return true;
                case '\\': decoded = '\\'; return true;
                case '"':  decoded = '"';  return true;
                case '{':  decoded = '{';  return true;
                case '}':  decoded = '}';  return true;
                default:   return false;
            }
        }
    }

    ExprPtr Parser::ParseString(const Token& token)
    {
        std::string_view body = token.Text.substr(1);
        if (token.Text.size() >= 2 && body.ends_with('"'))
            body.remove_suffix(1);

        const auto locationAt = [&token](const usize index)
        {
            const u32 shift = 1 + static_cast<u32>(index);
            return SourceLocation{ token.Location.Offset + shift, token.Location.Line, token.Location.Column + shift };
        };

        std::vector<std::string> texts(1);
        std::vector<ExprPtr> parts;
        bool ok = true;

        usize i = 0;
        while (i < body.size())
        {
            const char c = body[i];

            if (c == '\\')
            {
                char decoded = '\0';
                if (i + 1 >= body.size() || !DecodeEscape(body[i + 1], decoded))
                {
                    const std::string_view sequence = body.substr(i, 2);
                    m_Diagnostics.Error(locationAt(i), static_cast<u32>(sequence.size()),
                                        std::format("Unknown escape sequence '{}'", sequence));
                    ok = false;
                    i += 2;
                    continue;
                }

                texts.back() += decoded;
                i += 2;
                continue;
            }

            if (c == '{')
            {
                usize end = i + 1;
                u32 depth = 0;
                while (end < body.size())
                {
                    if (body[end] == '{')
                        depth++;
                    else if (body[end] == '}')
                    {
                        if (depth == 0) break;

                        depth--;
                    }
                    end++;
                }

                if (end >= body.size())
                {
                    m_Diagnostics.Error(locationAt(i), 1, "Unclosed '{' in string, write \\{ for a literal brace");
                    return nullptr;
                }

                const std::string_view inner = body.substr(i + 1, end - i - 1);
                if (inner.find_first_not_of(" \t") == std::string_view::npos)
                {
                    m_Diagnostics.Error(locationAt(i), static_cast<u32>(end - i + 1), "Empty interpolation in string");
                    ok = false;
                } else
                {
                    ExprPtr part = ParseInterpolation(inner, locationAt(i + 1));
                    if (part)
                        parts.push_back(std::move(part));
                    else
                        ok = false;
                }

                texts.emplace_back();
                i = end + 1;
                continue;
            }

            texts.back() += c;
            i++;
        }

        if (!ok)
            return nullptr;

        if (parts.empty())
        {
            auto literal = std::make_unique<LiteralExpr>(token.Location);
            literal->Type = LiteralKind::String;
            literal->Text = token.Text;
            literal->StringValue = std::move(texts.front());
            return literal;
        }

        auto interpolated = std::make_unique<InterpolatedStringExpr>(token.Location);
        interpolated->Texts = std::move(texts);
        interpolated->Parts = std::move(parts);
        return interpolated;
    }

    ExprPtr Parser::ParseInterpolation(const std::string_view text, const SourceLocation origin)
    {
        const auto shift = [origin](const SourceLocation location)
        {
            return SourceLocation{ origin.Offset + location.Offset, origin.Line, origin.Column + location.Column - 1 };
        };

        DiagnosticBag lexerDiagnostics;
        Lexer lexer(text, lexerDiagnostics);
        std::vector<Token> tokens = lexer.Tokenize();

        for (const Diagnostic& diagnostic : lexerDiagnostics.All())
            m_Diagnostics.Report(diagnostic.Level, shift(diagnostic.Location), diagnostic.Length, diagnostic.Message);

        if (lexerDiagnostics.HasErrors())
            return nullptr;

        for (Token& token : tokens)
            token.Location = shift(token.Location);

        Parser parser(tokens, m_Diagnostics);
        return parser.ParseSingleExpression();
    }
}
