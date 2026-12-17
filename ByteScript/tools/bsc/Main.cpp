#include "ByteScript/Version.h"

#include <print>

int main(const int argc, char* argv[])
{
    std::println("ByteScript compiler {}", ByteScript::VersionString);

    if (argc < 2)
    {
        std::println("Usage: bsc <file.bs>");
        return 1;
    }

    std::println("Compiling {} is not implemented yet", argv[1]);
    return 0;
}
