#include "ByteScript/Compilation.h"
#include "ByteScript/Lexer.h"
#include "ByteScript/Parser.h"
#include "ByteScript/TypeChecker.h"

#include <algorithm>
#include <cassert>
#include <format>
#include <unordered_set>
#include <utility>

namespace ByteScript
{
    namespace
    {
        SourceLocation LocateText(const SourceFile& file, const std::string_view text)
        {
            const char* begin = file.Text.data();
            if (text.data() < begin || text.data() > begin + file.Text.size())
                return {};

            const usize offset = static_cast<usize>(text.data() - begin);

            SourceLocation location;
            location.Offset = static_cast<u32>(offset);
            for (usize i = 0; i < offset; i++)
            {
                if (file.Text[i] == '\n')
                {
                    location.Line++;
                    location.Column = 1;
                } else
                    location.Column++;
            }

            return location;
        }

        void ErrorAt(SourceFile& file, const std::string_view text, std::string message)
        {
            const u32 length = std::max<u32>(static_cast<u32>(text.size()), 1);
            file.Diagnostics.Error(LocateText(file, text), length, std::move(message));
        }

        bool HasAnnotation(const std::vector<Annotation>& annotations, const std::string_view name)
        {
            return std::ranges::any_of(annotations, [name](const Annotation& annotation) { return annotation.Name == name; });
        }
    }

    Compilation::Compilation(const NativeRegistry& registry)
        : m_Registry(registry), m_Natives(std::make_unique<SourceFile>())
    {
        m_Natives->Name = "<native>";
        m_Natives->Path = "<native>";
    }

    SourceFile& Compilation::AddFile(std::string name, std::string path, std::string text)
    {
        assert(!m_Analyzed && "Files must be added before Analyze()");

        auto file = std::make_unique<SourceFile>();
        file->Name = std::move(name);
        file->Path = std::move(path);
        file->Text = std::move(text);

        m_Files.push_back(std::move(file));
        return *m_Files.back();
    }

    void Compilation::Analyze()
    {
        assert(!m_Analyzed && "Analyze() can only run once");
        m_Analyzed = true;

        m_Natives->Text = m_Registry.BuildSource();
        Parse(*m_Natives);
        for (const std::unique_ptr<SourceFile>& file : m_Files)
            Parse(*file);

        DeclareTypes(*m_Natives, true);
        for (const std::unique_ptr<SourceFile>& file : m_Files)
            DeclareTypes(*file, false);

        for (const std::unique_ptr<TypeSymbol>& symbol : m_TypeSymbols)
            ResolveHeader(*symbol);
        BreakInheritanceCycles();

        DeclareGlobalFunctions();
        for (const std::unique_ptr<TypeSymbol>& symbol : m_TypeSymbols)
            ResolveMembers(*symbol);

        TypeChecker checker(*this);
        checker.CheckAll();
    }

    bool Compilation::HasErrors() const
    {
        if (m_Natives->Diagnostics.HasErrors())
            return true;

        return std::ranges::any_of(m_Files, [](const std::unique_ptr<SourceFile>& file)
        {
            return file->Diagnostics.HasErrors();
        });
    }

    const TypeSymbol* Compilation::FindType(const std::string_view name) const
    {
        return FindMutableType(name);
    }

    TypeSymbol* Compilation::FindMutableType(const std::string_view name) const
    {
        const auto it = m_TypesByName.find(name);
        return it != m_TypesByName.end() ? it->second : nullptr;
    }

    const FunctionSymbol* Compilation::FindGlobalFunction(const std::string_view name) const
    {
        const auto it = m_GlobalFunctionsByName.find(name);
        return it != m_GlobalFunctionsByName.end() ? it->second : nullptr;
    }

    const Type* Compilation::TypeOf(const Expr& expr) const
    {
        const auto it = m_ExpressionTypes.find(&expr);
        return it != m_ExpressionTypes.end() ? it->second : nullptr;
    }

    void Compilation::Parse(SourceFile& file)
    {
        Lexer lexer(file.Text, file.Diagnostics);
        file.Tokens = lexer.Tokenize();

        Parser parser(file.Tokens, file.Diagnostics);
        file.Syntax = parser.ParseFile();
    }

    void Compilation::DeclareTypes(SourceFile& file, const bool isNative)
    {
        for (const EnumDecl& declaration : file.Syntax.Enums)
        {
            if (TypeSymbol* symbol = DeclareType(file, declaration.Name, TypeSymbolKind::Enum, isNative))
                symbol->SyntaxEnum = &declaration;
        }

        for (const TypeDecl& declaration : file.Syntax.Types)
        {
            TypeSymbolKind kind = TypeSymbolKind::Class;
            if (declaration.Kind == TypeKind::Struct)
                kind = TypeSymbolKind::Struct;
            else if (declaration.Kind == TypeKind::Trait)
                kind = TypeSymbolKind::Trait;

            if (TypeSymbol* symbol = DeclareType(file, declaration.Name, kind, isNative))
                symbol->SyntaxType = &declaration;
        }

        if (!isNative && file.Syntax.IsScript())
        {
            if (TypeSymbol* symbol = DeclareType(file, file.Name, TypeSymbolKind::Script, false))
            {
                symbol->SyntaxScript = &file.Syntax;
                file.Script = symbol;
            }
        }
    }

    TypeSymbol* Compilation::DeclareType(SourceFile& file, const std::string_view name,
                                         const TypeSymbolKind kind, const bool isNative)
    {
        if (m_Types.FindBuiltin(name) || name == "List")
        {
            ErrorAt(file, name, std::format("'{}' is a built-in type", name));
            return nullptr;
        }

        if (m_TypesByName.contains(name))
        {
            ErrorAt(file, name, std::format("Type '{}' is already declared", name));
            return nullptr;
        }

        auto symbol = std::make_unique<TypeSymbol>();
        symbol->Name = name;
        symbol->Kind = kind;
        symbol->Location = LocateText(file, name);
        symbol->File = &file;
        symbol->IsNative = isNative;
        symbol->SelfType = m_Types.CreateNamed(std::string(name), symbol.get());

        TypeSymbol* result = symbol.get();
        m_TypesByName.emplace(name, result);
        m_TypeSymbols.push_back(std::move(symbol));
        return result;
    }

    void Compilation::ResolveHeader(TypeSymbol& symbol)
    {
        SourceFile& file = *symbol.File;

        std::optional<std::string_view> baseName;
        if (symbol.SyntaxType)
            baseName = symbol.SyntaxType->Base;
        else if (symbol.SyntaxScript)
            baseName = symbol.SyntaxScript->Extends;

        if (baseName)
        {
            TypeSymbol* base = FindMutableType(*baseName);
            std::string problem;

            if (!base)
                problem = std::format("Unknown type '{}'", *baseName);
            else
            {
                switch (symbol.Kind)
                {
                    case TypeSymbolKind::Struct:
                        problem = "Structs cannot extend other types, use a trait instead";
                        break;

                    case TypeSymbolKind::Trait:
                        problem = "Traits cannot extend other types";
                        break;

                    case TypeSymbolKind::Class:
                        if (base->Kind != TypeSymbolKind::Class)
                            problem = std::format("A class can only extend another class, '{}' is a {}",
                                                  base->Name, KindName(base->Kind));
                        break;

                    case TypeSymbolKind::Script:
                        if (base->Kind != TypeSymbolKind::Script &&
                            !(base->Kind == TypeSymbolKind::Class && base->IsNative))
                            problem = "A script can only extend another script or an engine class";
                        break;

                    case TypeSymbolKind::Enum:
                        break;
                }
            }

            if (problem.empty())
                symbol.Base = base;
            else
                ErrorAt(file, *baseName, std::move(problem));
        } else if (symbol.Kind == TypeSymbolKind::Script)
            symbol.Base = FindMutableType(m_Registry.GetDefaultScriptBase());

        if (!symbol.SyntaxType) return;

        for (const std::string_view name : symbol.SyntaxType->Interfaces)
        {
            TypeSymbol* trait = FindMutableType(name);

            if (!trait)
                ErrorAt(file, name, std::format("Unknown type '{}'", name));
            else if (trait->Kind != TypeSymbolKind::Trait)
                ErrorAt(file, name, std::format("'{}' is not a trait", name));
            else if (symbol.Kind == TypeSymbolKind::Trait)
                ErrorAt(file, name, "Traits cannot implement other traits");
            else if (std::ranges::contains(symbol.Traits, trait))
                ErrorAt(file, name, std::format("'{}' is implemented twice", name));
            else
                symbol.Traits.push_back(trait);
        }
    }

    void Compilation::BreakInheritanceCycles()
    {
        for (const std::unique_ptr<TypeSymbol>& symbol : m_TypeSymbols)
        {
            usize steps = 0;
            for (const TypeSymbol* type = symbol->Base; type; type = type->Base)
            {
                if (type == symbol.get())
                {
                    ErrorAt(*symbol->File, symbol->Name, std::format("Inheritance cycle: '{}' extends itself", symbol->Name));
                    symbol->Base = nullptr;
                    break;
                }

                if (++steps > m_TypeSymbols.size()) break;
            }
        }
    }

    void Compilation::DeclareGlobalFunctions()
    {
        for (const FnDecl& declaration : m_Natives->Syntax.Members.Functions)
        {
            if (m_GlobalFunctionsByName.contains(declaration.Name))
            {
                ErrorAt(*m_Natives, declaration.Name,
                        std::format("Function '{}' is registered twice", declaration.Name));
                continue;
            }

            std::unique_ptr<FunctionSymbol> function = ResolveFunction(*m_Natives, declaration, nullptr, true);
            m_GlobalFunctionsByName.emplace(function->Name, function.get());
            m_GlobalFunctions.push_back(std::move(function));
        }
    }

    void Compilation::ResolveMembers(TypeSymbol& symbol)
    {
        if (symbol.SyntaxEnum)
        {
            std::unordered_set<std::string_view> names;
            for (const std::string_view member : symbol.SyntaxEnum->Members)
            {
                if (names.insert(member).second)
                    symbol.EnumMembers.push_back(member);
                else
                    ErrorAt(*symbol.File, member, std::format("Enum member '{}' is declared twice", member));
            }
            return;
        }

        if (symbol.SyntaxType)
            ResolveMemberList(symbol, symbol.SyntaxType->Members);
        else if (symbol.SyntaxScript)
            ResolveMemberList(symbol, symbol.SyntaxScript->Members);
    }

    void Compilation::ResolveMemberList(TypeSymbol& symbol, const MemberList& members)
    {
        SourceFile& file = *symbol.File;
        const bool allowsVirtual = symbol.Kind == TypeSymbolKind::Class || symbol.Kind == TypeSymbolKind::Script;

        std::unordered_set<std::string_view> names;
        const auto declareName = [&](const std::string_view name)
        {
            if (names.insert(name).second)
                return true;

            ErrorAt(file, name, std::format("'{}' is already declared in '{}'", name, symbol.Name));
            return false;
        };

        for (const VarDecl& declaration : members.Fields)
        {
            if (!declareName(declaration.Name)) continue;

            FieldSymbol field;
            field.Name = declaration.Name;
            field.Location = LocateText(file, declaration.Name);
            field.Syntax = &declaration;
            field.FieldType = declaration.Type ? ResolveType(file, *declaration.Type) : nullptr;
            field.IsMutable = declaration.IsMutable;
            field.IsPrivate = declaration.Modifiers.IsPrivate;
            field.IsStatic = declaration.Modifiers.IsStatic;
            field.IsWeak = declaration.Modifiers.IsWeak;
            field.IsExported = HasAnnotation(declaration.Annotations, "export");

            if (field.IsExported && symbol.Kind != TypeSymbolKind::Script)
                ErrorAt(file, declaration.Name, "@export is only allowed on script fields");

            if (declaration.Modifiers.IsVirtual || declaration.Modifiers.IsOverride)
                ErrorAt(file, declaration.Name, "'virtual' and 'override' are only allowed on functions");

            symbol.Fields.push_back(std::move(field));
        }

        bool hasConstructor = false;
        for (const FnDecl& declaration : members.Functions)
        {
            if (declaration.IsConstructor)
            {
                if (hasConstructor)
                {
                    ErrorAt(file, declaration.Name, std::format("'{}' can only have one 'init'", symbol.Name));
                    continue;
                }

                hasConstructor = true;

                if (declaration.ReturnType)
                    ErrorAt(file, declaration.Name, "'init' cannot have a return type");
            } else if (!declareName(declaration.Name))
                continue;

            if (!symbol.IsNative)
            {
                if (symbol.Kind == TypeSymbolKind::Trait && declaration.Body)
                    ErrorAt(file, declaration.Name, "Trait functions cannot have a body");
                else if (symbol.Kind != TypeSymbolKind::Trait && !declaration.Body)
                    ErrorAt(file, declaration.Name, std::format("Function '{}' needs a body", declaration.Name));
            }

            const ModifierSet& modifiers = declaration.Modifiers;
            if ((modifiers.IsVirtual || modifiers.IsOverride) && !allowsVirtual)
                ErrorAt(file, declaration.Name, "'virtual' and 'override' are only allowed in classes and scripts");
            else if (modifiers.IsVirtual && modifiers.IsOverride)
                ErrorAt(file, declaration.Name, "Use either 'virtual' or 'override', an override is virtual itself");

            if (modifiers.IsWeak)
                ErrorAt(file, declaration.Name, "'weak' is only allowed on fields");

            symbol.Functions.push_back(ResolveFunction(file, declaration, &symbol, symbol.IsNative));
        }

        for (const SignalDecl& declaration : members.Signals)
        {
            if (!declareName(declaration.Name)) continue;

            if (symbol.Kind != TypeSymbolKind::Script && symbol.Kind != TypeSymbolKind::Class)
                ErrorAt(file, declaration.Name, "Signals are only allowed in scripts and classes");

            SignalSymbol signal;
            signal.Name = declaration.Name;
            signal.Location = LocateText(file, declaration.Name);
            signal.Parameters = ResolveParameters(file, declaration.Parameters);
            symbol.Signals.push_back(std::move(signal));
        }
    }

    std::unique_ptr<FunctionSymbol> Compilation::ResolveFunction(SourceFile& file, const FnDecl& declaration,
                                                                 TypeSymbol* owner, const bool isNative)
    {
        auto function = std::make_unique<FunctionSymbol>();
        function->Name = declaration.Name;
        function->Location = LocateText(file, declaration.Name);
        function->Syntax = &declaration;
        function->Owner = owner;
        function->Parameters = ResolveParameters(file, declaration.Parameters);
        function->ReturnType = declaration.ReturnType ? ResolveType(file, *declaration.ReturnType) : m_Types.Void();
        function->IsConstructor = declaration.IsConstructor;
        function->IsStatic = declaration.Modifiers.IsStatic;
        function->IsPrivate = declaration.Modifiers.IsPrivate;
        function->IsVirtual = declaration.Modifiers.IsVirtual;
        function->IsOverride = declaration.Modifiers.IsOverride;
        function->IsNative = isNative;
        return function;
    }

    std::vector<ParameterSymbol> Compilation::ResolveParameters(SourceFile& file,
                                                                const std::vector<Parameter>& parameters)
    {
        std::vector<ParameterSymbol> result;
        std::unordered_set<std::string_view> names;

        for (const Parameter& parameter : parameters)
        {
            if (!names.insert(parameter.Name).second)
                ErrorAt(file, parameter.Name, std::format("Parameter '{}' is declared twice", parameter.Name));

            result.push_back({ parameter.Name, ResolveType(file, parameter.Type), parameter.Default != nullptr });
        }

        return result;
    }

    const Type* Compilation::ResolveType(SourceFile& file, const TypeRef& reference)
    {
        const u32 length = std::max<u32>(static_cast<u32>(reference.Name.size()), 1);
        const Type* type = nullptr;

        if (reference.Name == "List")
        {
            if (reference.Arguments.size() != 1)
            {
                file.Diagnostics.Error(reference.Location, length,
                                       "'List' needs exactly one type argument, e.g. List<i32>");
                return m_Types.Error();
            }

            const Type* element = ResolveType(file, reference.Arguments.front());
            type = element->IsError() ? m_Types.Error() : m_Types.GetList(element);
        } else
        {
            if (!reference.Arguments.empty())
            {
                file.Diagnostics.Error(reference.Location, length,
                                       std::format("Type '{}' takes no type arguments", reference.Name));
                return m_Types.Error();
            }

            type = m_Types.FindBuiltin(reference.Name);
            if (!type)
            {
                if (const TypeSymbol* symbol = FindMutableType(reference.Name))
                    type = symbol->SelfType;
            }

            if (!type)
            {
                file.Diagnostics.Error(reference.Location, length, std::format("Unknown type '{}'", reference.Name));
                return m_Types.Error();
            }
        }

        return reference.IsOptional ? m_Types.GetOptional(type) : type;
    }
}
