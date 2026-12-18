#include "ByteScript/AstPrinter.h"
#include "ByteScript/Diagnostics.h"
#include "ByteScript/Lexer.h"
#include "ByteScript/Parser.h"
#include "ByteScript/Version.h"

#include <cstdlib>
#include <fstream>
#include <print>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using namespace ByteScript;

    void PrintUsage()
    {
        std::println("ByteScript compiler {}", VersionString);
        std::println("Usage: bsc <file.bs>             parse a file and print its syntax tree");
        std::println("       bsc --tokens <file.bs>    print the tokens of a file");
        std::println("       bsc --expr \"<expression>\" parse one expression and print it");
    }

    void PrintDiagnostics(const DiagnosticBag& diagnostics, const std::string_view fileName)
    {
        for (const Diagnostic& diagnostic : diagnostics.All())
            std::println(stderr, "{}", DiagnosticBag::Format(diagnostic, fileName));
    }

    bool ReadFile(const std::string& path, std::string& contents)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            std::println(stderr, "Cannot open {}", path);
            return false;
        }

        std::stringstream buffer;
        buffer << file.rdbuf();
        contents = buffer.str();
        return true;
    }

    int PrintExpression(const std::string& source)
    {
        DiagnosticBag diagnostics;
        Lexer lexer(source, diagnostics);
        const std::vector<Token> tokens = lexer.Tokenize();

        Parser parser(tokens, diagnostics);
        const ExprPtr expression = parser.ParseSingleExpression();

        if (expression && !diagnostics.HasErrors())
            std::println("{}", ToSExpression(*expression));

        PrintDiagnostics(diagnostics, "<expr>");
        return diagnostics.HasErrors() ? 1 : 0;
    }

    int PrintTokens(const std::string& path)
    {
        std::string source;
        if (!ReadFile(path, source))
            return 1;

        DiagnosticBag diagnostics;
        Lexer lexer(source, diagnostics);
        const std::vector<Token> tokens = lexer.Tokenize();

        for (const Token& token : tokens)
        {
            const std::string_view text = token.Kind == TokenKind::Newline ? std::string_view("\\n") : token.Text;
            std::println("{}:{}  {}  {}", token.Location.Line, token.Location.Column, TokenKindName(token.Kind), text);
        }

        PrintDiagnostics(diagnostics, path);
        return diagnostics.HasErrors() ? 1 : 0;
    }

    int PrintAst(const std::string& path)
    {
        std::string source;
        if (!ReadFile(path, source))
            return EXIT_FAILURE;

        DiagnosticBag diagnostics;
        Lexer lexer(source, diagnostics);
        const std::vector<Token> tokens = lexer.Tokenize();

        Parser parser(tokens, diagnostics);
        const ScriptFile file = parser.ParseFile();

        std::println("{}", ToSExpression(file));
        std::println(stderr, "{} ({})", path, file.IsScript() ? "script" : "module");

        PrintDiagnostics(diagnostics, path);
        return diagnostics.HasErrors() ? EXIT_FAILURE : EXIT_SUCCESS;
    }
}

int main(const int argc, char* argv[])
{
    if (argc < 2)
    {
        PrintUsage();
        return EXIT_FAILURE;
    }

    const std::string_view command = argv[1];

    if (command == "--expr" || command == "--tokens")
    {
        if (argc < 3)
        {
            PrintUsage();
            return EXIT_FAILURE;
        }

        return command == "--expr" ? PrintExpression(argv[2]) : PrintTokens(argv[2]);
    }

    return PrintAst(argv[1]);
}
