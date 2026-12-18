#pragma once

#include "ByteScript/Ast.h"
#include "ByteScript/SourceLocation.h"
#include "ByteScript/Core/Types.h"

#include <cassert>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace ByteScript
{
    struct Annotation
    {
        SourceLocation Location;
        std::string_view Name;
        std::vector<ExprPtr> Arguments;
    };

    struct ModifierSet
    {
        bool IsPrivate = false;
        bool IsStatic = false;
        bool IsVirtual = false;
        bool IsOverride = false;
        bool IsWeak = false;

        [[nodiscard]] bool Any() const { return IsPrivate || IsStatic || IsVirtual || IsOverride || IsWeak; }
    };

    struct VarDecl
    {
        SourceLocation Location;
        std::vector<Annotation> Annotations;
        ModifierSet Modifiers;
        bool IsMutable = true;
        std::string_view Name;
        std::optional<TypeRef> Type;
        ExprPtr Initializer;
    };

    enum class StmtKind : u8
    {
        Block, Var, Expression, Assign, If, While, For, Match, Return, Break, Continue, Wait
    };

    struct Stmt
    {
        const StmtKind Kind;
        SourceLocation Location;

        Stmt(const StmtKind kind, const SourceLocation location) : Kind(kind), Location(location) {}
        virtual ~Stmt() = default;

        Stmt(const Stmt&) = delete;
        Stmt& operator=(const Stmt&) = delete;
    };

    using StmtPtr = std::unique_ptr<Stmt>;

    template<StmtKind K>
    struct StmtBase : Stmt
    {
        static constexpr StmtKind StaticKind = K;

        explicit StmtBase(const SourceLocation location) : Stmt(K, location) {}
    };

    template<typename T>
    [[nodiscard]] const T& As(const Stmt& stmt)
    {
        assert(stmt.Kind == T::StaticKind);
        return static_cast<const T&>(stmt);
    }

    template<typename T>
    [[nodiscard]] const T* TryAs(const Stmt& stmt)
    {
        return stmt.Kind == T::StaticKind ? static_cast<const T*>(&stmt) : nullptr;
    }

    struct BlockStmt final : StmtBase<StmtKind::Block>
    {
        using StmtBase::StmtBase;

        std::vector<StmtPtr> Statements;
    };

    struct VarStmt final : StmtBase<StmtKind::Var>
    {
        using StmtBase::StmtBase;

        VarDecl Decl;
    };

    struct ExprStmt final : StmtBase<StmtKind::Expression>
    {
        using StmtBase::StmtBase;

        ExprPtr Expression;
    };

    enum class AssignOp : u8
    {
        Assign, Add, Subtract, Multiply, Divide, Remainder
    };

    struct AssignStmt final : StmtBase<StmtKind::Assign>
    {
        using StmtBase::StmtBase;

        AssignOp Op = AssignOp::Assign;
        ExprPtr Target;
        ExprPtr Value;
    };

    struct IfStmt final : StmtBase<StmtKind::If>
    {
        using StmtBase::StmtBase;

        ExprPtr Condition;
        StmtPtr Then;
        StmtPtr Else;
    };

    struct WhileStmt final : StmtBase<StmtKind::While>
    {
        using StmtBase::StmtBase;

        ExprPtr Condition;
        StmtPtr Body;
    };

    struct ForStmt final : StmtBase<StmtKind::For>
    {
        using StmtBase::StmtBase;

        std::string_view Variable;
        ExprPtr Iterable;
        StmtPtr Body;
    };

    struct MatchArm
    {
        SourceLocation Location;
        std::vector<ExprPtr> Patterns;
        bool IsWildcard = false;
        StmtPtr Body;
    };

    struct MatchStmt final : StmtBase<StmtKind::Match>
    {
        using StmtBase::StmtBase;

        ExprPtr Subject;
        std::vector<MatchArm> Arms;
    };

    struct ReturnStmt final : StmtBase<StmtKind::Return>
    {
        using StmtBase::StmtBase;

        ExprPtr Value;
    };

    struct BreakStmt final : StmtBase<StmtKind::Break>
    {
        using StmtBase::StmtBase;
    };

    struct ContinueStmt final : StmtBase<StmtKind::Continue>
    {
        using StmtBase::StmtBase;
    };

    struct WaitStmt final : StmtBase<StmtKind::Wait>
    {
        using StmtBase::StmtBase;

        bool IsUntil = false;
        ExprPtr Value;
    };
}
