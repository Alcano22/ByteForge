find_package(Catch2 3 CONFIG REQUIRED)

add_executable(ByteScriptTests
        DiagnosticsTests.cpp
        LexerTests.cpp
        ParserTests.cpp
        FileParserTests.cpp
        StringTests.cpp
        SymbolTests.cpp
        TypeCheckerTests.cpp
)

target_link_libraries(ByteScriptTests
    PRIVATE
        ByteScript
        Catch2::Catch2WithMain
        ByteForgeWarnings
)

add_test(NAME ByteScriptTests COMMAND ByteScriptTests)
