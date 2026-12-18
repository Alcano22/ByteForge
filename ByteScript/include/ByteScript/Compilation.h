#pragma once

#include "ByteScript/AstDecl.h"
#include "ByteScript/Diagnostics.h"
#include "ByteScript/NativeRegistry.h"
#include "ByteScript/Symbols.h"
#include "ByteScript/Token.h"
#include "ByteScript/TypeSystem.h"

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ByteScript
{
    struct SourceFile
    {
        std::string Name;
        std::string Path;
        std::string Text;

        DiagnosticBag Diagnostics;
        std::vector<Token> Tokens;
        ScriptFile Syntax;
        TypeSymbol* Script = nullptr;
    };

    class Compilation
    {
    public:
        explicit Compilation(const NativeRegistry& registry);

        Compilation(const Compilation&) = delete;
        Compilation& operator=(const Compilation&) = delete;

        SourceFile& AddFile(std::string name, std::string path, std::string text);

        void Analyze();

        [[nodiscard]] bool HasErrors() const;
        [[nodiscard]] const SourceFile& Natives() const { return *m_Natives; }
        [[nodiscard]] const std::vector<std::unique_ptr<SourceFile>>& Files() const { return m_Files; }
        [[nodiscard]] TypeTable& Types() { return m_Types; }

        [[nodiscard]] const TypeSymbol* FindType(std::string_view name) const;
        [[nodiscard]] const FunctionSymbol* FindGlobalFunction(std::string_view name) const;
        [[nodiscard]] const Type* TypeOf(const Expr& expr) const;

    private:
        void Parse(SourceFile& file);
        void DeclareTypes(SourceFile& file, bool isNative);
        TypeSymbol* DeclareType(SourceFile& file, std::string_view name, TypeSymbolKind kind, bool isNative);
        void ResolveHeader(TypeSymbol& symbol);
        void BreakInheritanceCycles();
        void DeclareGlobalFunctions();
        void ResolveMembers(TypeSymbol& symbol);
        void ResolveMemberList(TypeSymbol& symbol, const MemberList& members);
        std::unique_ptr<FunctionSymbol> ResolveFunction(SourceFile& file, const FnDecl& declaration, TypeSymbol* owner, bool isNative);
        std::vector<ParameterSymbol> ResolveParameters(SourceFile& file, const std::vector<Parameter>& parameters);
        const Type* ResolveType(SourceFile& file, const TypeRef& reference);
        TypeSymbol* FindMutableType(std::string_view name) const;

    private:
        friend class TypeChecker;

        const NativeRegistry& m_Registry;
        TypeTable m_Types;
        std::unique_ptr<SourceFile> m_Natives;
        std::vector<std::unique_ptr<SourceFile>> m_Files;
        std::vector<std::unique_ptr<TypeSymbol>> m_TypeSymbols;
        std::unordered_map<std::string_view, TypeSymbol*> m_TypesByName;
        std::vector<std::unique_ptr<FunctionSymbol>> m_GlobalFunctions;
        std::unordered_map<std::string_view, FunctionSymbol*> m_GlobalFunctionsByName;
        std::unordered_map<const Expr*, const Type*> m_ExpressionTypes;
        bool m_Analyzed = false;
    };
}
