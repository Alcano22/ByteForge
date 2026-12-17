#include "ByteScript/Diagnostics.h"
#include "ByteScript/Lexer.h"
#include "ByteScript/Version.h"
#include "ByteScript/AstPrinter.h"
#include "ByteScript/Parser.h"

#include <fstream>
#include <print>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    int PrintExpression(const std::string& source)
    {
        using namespace ByteScript;

        DiagnosticBag diagnostics;
        Lexer lexer(source, diagnostics);
        const std::vector<Token> tokens = lexer.Tokenize();

        Parser parser(tokens, diagnostics);
        const ExprPtr expression = parser.ParseSingleExpression();

        if (expression && !diagnostics.HasErrors())
            std::println("{}", ToSExpression(*expression));

        for (const Diagnostic& diagnostic : diagnostics.All())
            std::println(stderr, "{}", DiagnosticBag::Format(diagnostic, "<expr>"));

        return diagnostics.HasErrors() ? EXIT_FAILURE : EXIT_SUCCESS;
    }
}

int main(const int argc, char* argv[])
{
    using namespace ByteScript;

    if (argc < 2)
    {
        std::println("ByteScript compiler {}", VersionString);
        std::println("Usage: bsc <file.bs>");
        return EXIT_FAILURE;
    }

    if (std::string_view(argv[1]) == "--expr")
    {
        if (argc < 3)
        {
            std::println(stderr, "Usage: bsc --expr \"<expression>\"");
            return 1;
        }

        return PrintExpression(argv[2]);
    }

    const std::string path = argv[1];
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        std::println(stderr, "Cannot open {}", path);
        return EXIT_FAILURE;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    const std::string source = buffer.str();

    DiagnosticBag diagnostics;
    Lexer lexer(source, diagnostics);
    const std::vector<Token> tokens = lexer.Tokenize();

    for (const Token& token : tokens)
    {
        const std::string_view text = token.Kind == TokenKind::Newline ? std::string_view("\\n") : token.Text;
        std::println("{}:{}  {}  {}", token.Location.Line, token.Location.Column, TokenKindName(token.Kind), text);
    }

    for (const Diagnostic& diagnostic : diagnostics.All())
        std::println(stderr, "{}", DiagnosticBag::Format(diagnostic, path));

    return diagnostics.HasErrors() ? EXIT_FAILURE : EXIT_SUCCESS;
}
