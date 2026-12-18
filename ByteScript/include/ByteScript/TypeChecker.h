#pragma once

#include "ByteScript/Ast.h"
#include "ByteScript/AstStmt.h"
#include "ByteScript/Symbols.h"
#include "ByteScript/TypeSystem.h"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ByteScript
{
    class Compilation;
    struct SourceFile;

    class TypeChecker
    {
    public:
        explicit TypeChecker(Compilation& compilation);

        void CheckAll();

    private:
        struct Local
        {
            const Type* LocalType = nullptr;
            bool IsMutable = false;
        };

        using Scope = std::unordered_map<std::string_view, Local>;

        struct Context
        {
            SourceFile* File = nullptr;
            TypeSymbol* CurrentType = nullptr;
            const FunctionSymbol* CurrentFunction = nullptr;
            std::vector<Scope> Scopes;
        };

        struct Resolution
        {
            const Type* ResolvedType = nullptr;
            const FunctionSymbol* Function = nullptr;
            TypeSymbol* TypeName = nullptr;
            bool ThroughOptional = false;
            bool IsStatic = false;
        };

        enum class InferState : u8
        {
            Pending,
            InProgress,
            Done
        };

        void InferField(TypeSymbol& owner, FieldSymbol& field);
        const Type* FieldTypeOf(TypeSymbol& owner, FieldSymbol& field);
        void CheckFunction(TypeSymbol& owner, const FunctionSymbol& function);
        Context EnterType(TypeSymbol& type);

        void PushScope() { m_Context.Scopes.emplace_back(); }
        void PopScope() { m_Context.Scopes.pop_back(); }
        void DeclareLocal(std::string_view name, const Type* type, bool isMutable, SourceLocation location);
        [[nodiscard]] const Local* FindLocal(std::string_view name) const;

        void CheckStatement(const Stmt& stmt);
        void CheckBody(const Stmt& body);
        void CheckVar(const VarDecl& declaration);
        void CheckAssign(const AssignStmt& assignment);
        void CheckFor(const ForStmt& loop);
        void CheckReturn(const ReturnStmt& statement);

        const Type* Check(const Expr& expr, const Type* expected = nullptr);
        const Type* CheckExpected(const Expr& expr, const Type* target);
        const Type* CheckValue(const Expr& expr, std::string_view name);
        void CheckDiscarded(const Expr& expr);
        const Type* CheckKind(const Expr& expr, const Type* expected);
        const Type* CheckLiteral(const LiteralExpr& literal, const Type* expected);
        const Type* CheckUnary(const UnaryExpr& unary, const Type* expected);
        const Type* CheckBinary(const BinaryExpr& binary, const Type* expected);
        std::pair<const Type*, const Type*> CheckOperands(const Expr& left, const Expr& right, const Type* expected);
        const Type* CheckRange(const RangeExpr& range);
        const Type* CheckCast(const CastExpr& cast);
        const Type* CheckCall(const CallExpr& call);
        const Type* CheckConstructor(const CallExpr& call, TypeSymbol& type);
        void CheckArguments(const CallExpr& call, const std::vector<ParameterSymbol>& parameters, bool allowNames);
        const Type* CheckIndex(const IndexExpr& index);
        const Type* CheckLambda(const LambdaExpr& lambda, const Type* expected);
        const Type* CheckList(const ListExpr& list, const Type* expected);

        Resolution ResolveIdentifier(const IdentifierExpr& identifier);
        Resolution ResolveMember(const MemberExpr& member);
        Resolution ResolveCallee(const Expr& callee);
        Resolution LookupMember(const Type* object, std::string_view name, SourceLocation location);
        std::optional<Resolution> FindMember(TypeSymbol& type, std::string_view name, SourceLocation location);
        std::optional<Resolution> FindBuiltinMember(const Type* object, std::string_view name);
        void CheckAccess(bool isPrivate, const TypeSymbol& owner, std::string_view name, SourceLocation location);
        const Type* TypeOf(const Resolution& resolution);
        const Type* FunctionType(const FunctionSymbol& function);
        const Type* SignalType(const SignalSymbol& signal);
        const Type* ResolveType(const TypeRef& reference);

        [[nodiscard]] bool IsAssignable(const Type* from, const Type* to) const;
        const Type* SameNumeric(const BinaryExpr& binary, const Type* left, const Type* right, bool integersOnly);
        void Error(SourceLocation location, std::string message);
        void Warning(SourceLocation location, std::string message);

    private:
        Compilation& m_Compilation;
        TypeTable& m_Types;
        const Type* m_I32 = nullptr;
        const Type* m_F32 = nullptr;
        Context m_Context;
        std::unordered_map<const FieldSymbol*, InferState> m_FieldStates;
    };
}
