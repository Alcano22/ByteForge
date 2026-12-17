#include "ByteScript/Diagnostics.h"
#include "ByteScript/Lexer.h"
#include "ByteScript/Version.h"

#include <fstream>
#include <print>
#include <sstream>
#include <string>
#include <vector>

int main(const int argc, char* argv[])
{
    using namespace ByteScript;

    if (argc < 2)
    {
        std::println("ByteScript compiler {}", VersionString);
        std::println("Usage: bsc <file.bs>");
        return EXIT_FAILURE;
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
