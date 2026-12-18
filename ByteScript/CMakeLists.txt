add_library(ByteScript STATIC
        src/Diagnostics.cpp
        src/Token.cpp
        src/Lexer.cpp
        src/AstPrinter.cpp
        src/AstPrinterStatements.cpp
        src/Parser.cpp
        src/ParserStatements.cpp
        src/ParserDeclarations.cpp
        src/ParserStrings.cpp
        src/TypeSystem.cpp
        src/Symbols.cpp
        src/NativeRegistry.cpp
        src/Compilation.cpp
        src/TypeChecker.cpp
)

target_include_directories(ByteScript PUBLIC include)

target_link_libraries(ByteScript
    PRIVATE
        ByteForgeWarnings
)

add_executable(bsc tools/bsc/Main.cpp)

target_link_libraries(bsc
    PRIVATE
        ByteScript
        ByteForgeWarnings
)
