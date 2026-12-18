#pragma once

#include "ByteScript/SourceLocation.h"
#include "ByteScript/Core/Types.h"

#include <cassert>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ByteScript
{
    struct TypeRef
    {
        SourceLocation Location;
        std::string_view Name;
        std::vector<TypeRef> Arguments;
        bool IsOptional = false;
    };

    enum class UnaryOp : u8
    {
        Negate, Not, BitNot
    };

    enum class BinaryOp : u8
    {
        Add, Subtract, Multiply, Divide, Remainder,
        ShiftLeft, ShiftRight, BitAnd, BitXor, BitOr,
        Coalesce,
        Less, LessEqual, Greater, GreaterEqual, Equal, NotEqual,
        And, Or
    };

    enum class ExprKind : u8
    {
        Literal, Identifier, This, Unary, Binary, Range, Cast, Member, Call, Index, Lambda, List, InterpolatedString
    };

    struct Expr
    {
        Expr(const ExprKind kind, const SourceLocation location)
            : Kind(kind), Location(location) {}

        virtual ~Expr() = default;

        Expr(const Expr&) = delete;
        Expr& operator=(const Expr&) = delete;

        const ExprKind Kind;
        SourceLocation Location;
    };

    using ExprPtr = std::unique_ptr<Expr>;

    template<ExprKind K>
    struct ExprBase : Expr
    {
        static constexpr ExprKind StaticKind = K;

        explicit ExprBase(const SourceLocation location)
            : Expr(K, location) {}
    };

    template<typename T>
    [[nodiscard]] const T& As(const Expr& expr)
    {
        assert(expr.Kind == T::StaticKind);
        return static_cast<const T&>(expr);
    }

    template<typename T>
    [[nodiscard]] const T* TryAs(const Expr& expr)
    {
        return expr.Kind == T::StaticKind ? static_cast<const T*>(&expr) : nullptr;
    }

    enum class LiteralKind : u8
    {
        Integer, Float, String, Bool, Null
    };

    struct LiteralExpr final : ExprBase<ExprKind::Literal>
    {
        using ExprBase::ExprBase;

        LiteralKind Type = LiteralKind::Null;
        u64 IntegerValue = 0;
        f64 FloatValue = 0.0;
        bool BoolValue = false;
        std::string StringValue;
        std::string_view Text;
    };

    struct IdentifierExpr final : ExprBase<ExprKind::Identifier>
    {
        using ExprBase::ExprBase;

        std::string_view Name;
    };

    struct ThisExpr final : ExprBase<ExprKind::This>
    {
        using ExprBase::ExprBase;
    };

    struct UnaryExpr final : ExprBase<ExprKind::Unary>
    {
        using ExprBase::ExprBase;

        UnaryOp Op = UnaryOp::Negate;
        ExprPtr Operand;
    };

    struct BinaryExpr final : ExprBase<ExprKind::Binary>
    {
        using ExprBase::ExprBase;

        BinaryOp Op = BinaryOp::Add;
        ExprPtr Left;
        ExprPtr Right;
    };

    struct RangeExpr final : ExprBase<ExprKind::Range>
    {
        using ExprBase::ExprBase;

        ExprPtr Start;
        ExprPtr End;
        bool IsInclusive = false;
    };

    struct CastExpr final : ExprBase<ExprKind::Cast>
    {
        using ExprBase::ExprBase;

        ExprPtr Operand;
        TypeRef Type;
    };

    struct MemberExpr final : ExprBase<ExprKind::Member>
    {
        using ExprBase::ExprBase;

        ExprPtr Object;
        std::string_view Name;
        bool IsOptional = false;
    };

    struct Argument
    {
        std::string_view Name;
        ExprPtr Value;
    };

    struct CallExpr final : ExprBase<ExprKind::Call>
    {
        using ExprBase::ExprBase;

        ExprPtr Callee;
        std::vector<TypeRef> TypeArguments;
        std::vector<Argument> Arguments;
    };

    struct IndexExpr final : ExprBase<ExprKind::Index>
    {
        using ExprBase::ExprBase;

        ExprPtr Object;
        ExprPtr Index;
    };

    struct LambdaParam
    {
        std::string_view Name;
        std::optional<TypeRef> Type;
    };

    struct LambdaExpr final : ExprBase<ExprKind::Lambda>
    {
        using ExprBase::ExprBase;

        std::vector<LambdaParam> Parameters;
        ExprPtr Body;
    };

    struct ListExpr final : ExprBase<ExprKind::List>
    {
        using ExprBase::ExprBase;

        std::vector<ExprPtr> Elements;
    };

    struct InterpolatedStringExpr final : ExprBase<ExprKind::InterpolatedString>
    {
        using ExprBase::ExprBase;

        std::vector<std::string> Texts;
        std::vector<ExprPtr> Parts;
    };
}
