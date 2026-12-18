#include "ByteScript/TypeChecker.h"
#include "ByteScript/Compilation.h"

#include <algorithm>
#include <format>

namespace ByteScript
{
    namespace
    {
        bool IsNumberLiteral(const Expr& expr)
        {
            if (const auto* literal = TryAs<LiteralExpr>(expr))
                return literal->Type == LiteralKind::Integer || literal->Type == LiteralKind::Float;

            if (const auto* unary = TryAs<UnaryExpr>(expr))
                return unary->Op == UnaryOp::Negate && IsNumberLiteral(*unary->Operand);

            return false;
        }

        bool IsFloatLiteral(const Expr& expr)
        {
            if (const auto* literal = TryAs<LiteralExpr>(expr))
                return literal->Type == LiteralKind::Float;

            if (const auto* unary = TryAs<UnaryExpr>(expr))
                return unary->Op == UnaryOp::Negate && IsFloatLiteral(*unary->Operand);

            return false;
        }

        bool FitsInteger(const u64 value, const Type& type)
        {
            const u32 bits = type.Bits;
            const u32 valueBits = type.IsSigned ? bits - 1 : bits;
            if (valueBits >= 64)
                return true;

            return value <= (u64{ 1 } << valueBits) - 1;
        }

        const Type* Unwrap(const Type* type)
        {
            return type && type->Category == TypeCategory::Optional ? type->Element : type;
        }

        bool IsEnum(const Type* type)
        {
            return type->Category == TypeCategory::Named && type->Symbol->Kind == TypeSymbolKind::Enum;
        }

        std::string_view OperatorSymbol(const BinaryOp op)
        {
            switch (op)
            {
                case BinaryOp::Add:          return "+";
                case BinaryOp::Subtract:     return "-";
                case BinaryOp::Multiply:     return "*";
                case BinaryOp::Divide:       return "/";
                case BinaryOp::Remainder:    return "%";
                case BinaryOp::ShiftLeft:    return "<<";
                case BinaryOp::ShiftRight:   return ">>";
                case BinaryOp::BitAnd:       return "&";
                case BinaryOp::BitXor:       return "^";
                case BinaryOp::BitOr:        return "|";
                case BinaryOp::Coalesce:     return "??";
                case BinaryOp::Less:         return "<";
                case BinaryOp::LessEqual:    return "<=";
                case BinaryOp::Greater:      return ">";
                case BinaryOp::GreaterEqual: return ">=";
                case BinaryOp::Equal:        return "==";
                case BinaryOp::NotEqual:     return "!=";
                case BinaryOp::And:          return "&&";
                case BinaryOp::Or:           return "||";
            }

            return "?";
        }
    }

    TypeChecker::TypeChecker(Compilation& compilation)
        : m_Compilation(compilation),
          m_Types(compilation.Types()),
          m_I32(compilation.Types().FindBuiltin("i32")),
          m_F32(compilation.Types().FindBuiltin("f32")) {}

    void TypeChecker::CheckAll()
    {
        for (const std::unique_ptr<TypeSymbol>& symbol : m_Compilation.m_TypeSymbols)
        {
            if (symbol->IsNative) continue;

            for (FieldSymbol& field : symbol->Fields)
                InferField(*symbol, field);
        }

        for (const std::unique_ptr<TypeSymbol>& symbol : m_Compilation.m_TypeSymbols)
        {
            if (symbol->IsNative) continue;

            for (const std::unique_ptr<FunctionSymbol>& function : symbol->Functions)
                CheckFunction(*symbol, *function);
        }
    }

    TypeChecker::Context TypeChecker::EnterType(TypeSymbol& type)
    {
        Context context;
        context.File = type.File;
        context.CurrentType = &type;
        return std::exchange(m_Context, std::move(context));
    }

    void TypeChecker::InferField(TypeSymbol& owner, FieldSymbol& field)
    {
        InferState& state = m_FieldStates[&field];
        if (state == InferState::Done) return;

        if (state == InferState::InProgress)
        {
            owner.File->Diagnostics.Error(field.Location, static_cast<u32>(field.Name.size()),
                                          std::format("Cannot infer the type of '{}', it depends on itself, write its type", field.Name));
            field.FieldType = m_Types.Error();
            return;
        }

        state = InferState::InProgress;
        Context saved = EnterType(owner);

        const VarDecl& declaration = *field.Syntax;
        if (field.FieldType)
        {
            if (declaration.Initializer)
                CheckExpected(*declaration.Initializer, field.FieldType);
        } else
        {
            const Type* type = CheckValue(*declaration.Initializer, field.Name);
            if (!field.FieldType)
                field.FieldType = type;
        }

        m_Context = std::move(saved);
        state = InferState::Done;
    }

    const Type* TypeChecker::FieldTypeOf(TypeSymbol& owner, FieldSymbol& field)
    {
        if (!field.FieldType)
            InferField(owner, field);

        return field.FieldType ? field.FieldType : m_Types.Error();
    }

    void TypeChecker::CheckFunction(TypeSymbol& owner, const FunctionSymbol& function)
    {
        const FnDecl& declaration = *function.Syntax;
        if (!declaration.Body) return;

        Context saved = EnterType(owner);
        m_Context.CurrentFunction = &function;
        PushScope();

        for (usize i = 0; i < function.Parameters.size(); i++)
        {
            const ParameterSymbol& parameter = function.Parameters[i];
            if (declaration.Parameters[i].Default)
                CheckExpected(*declaration.Parameters[i].Default, parameter.ParameterType);

            m_Context.Scopes.back().emplace(parameter.Name, Local{ parameter.ParameterType, false });
        }

        CheckStatement(*declaration.Body);
        m_Context = std::move(saved);
    }

    void TypeChecker::DeclareLocal(const std::string_view name, const Type* type,
                                   const bool isMutable, const SourceLocation location)
    {
        if (!m_Context.Scopes.back().emplace(name, Local{ type, isMutable }).second)
            Error(location, std::format("'{}' is already declared in this scope", name));
    }

    const TypeChecker::Local* TypeChecker::FindLocal(const std::string_view name) const
    {
        for (auto scope = m_Context.Scopes.rbegin(); scope != m_Context.Scopes.rend(); ++scope)
        {
            if (const auto it = scope->find(name); it != scope->end())
                return &it->second;
        }

        return nullptr;
    }

    void TypeChecker::CheckStatement(const Stmt& stmt)
    {
        switch (stmt.Kind)
        {
            case StmtKind::Block:
                PushScope();
                for (const StmtPtr& child : As<BlockStmt>(stmt).Statements)
                    CheckStatement(*child);
                PopScope();
                return;

            case StmtKind::Var:
                CheckVar(As<VarStmt>(stmt).Decl);
                return;

            case StmtKind::Expression:
                (void)Check(*As<ExprStmt>(stmt).Expression);
                return;

            case StmtKind::Assign:
                CheckAssign(As<AssignStmt>(stmt));
                return;

            case StmtKind::If:
            {
                const auto& statement = As<IfStmt>(stmt);
                CheckExpected(*statement.Condition, m_Types.Bool());
                CheckBody(*statement.Then);
                if (statement.Else)
                    CheckBody(*statement.Else);
                return;
            }

            case StmtKind::While:
            {
                const auto& statement = As<WhileStmt>(stmt);
                CheckExpected(*statement.Condition, m_Types.Bool());
                CheckBody(*statement.Body);
                return;
            }

            case StmtKind::For:
                CheckFor(As<ForStmt>(stmt));
                return;

            case StmtKind::Match:
            {
                const auto& statement = As<MatchStmt>(stmt);
                (void)Check(*statement.Subject);

                for (const MatchArm& arm : statement.Arms)
                    CheckBody(*arm.Body);
                return;
            }

            case StmtKind::Return:
                CheckReturn(As<ReturnStmt>(stmt));
                return;

            case StmtKind::Break:
            case StmtKind::Continue:
                return;

            case StmtKind::Wait:
            {
                const auto& statement = As<WaitStmt>(stmt);
                CheckExpected(*statement.Value, statement.IsUntil ? m_Types.Bool() : m_F32);
                return;
            }
        }
    }

    void TypeChecker::CheckBody(const Stmt& body)
    {
        PushScope();
        CheckStatement(body);
        PopScope();
    }

    void TypeChecker::CheckVar(const VarDecl& declaration)
    {
        const Type* type = nullptr;

        if (declaration.Type)
        {
            type = ResolveType(*declaration.Type);
            if (declaration.Initializer)
                CheckExpected(*declaration.Initializer, type);
        } else
            type = CheckValue(*declaration.Initializer, declaration.Name);

        DeclareLocal(declaration.Name, type, declaration.IsMutable, declaration.Location);
    }

    void TypeChecker::CheckAssign(const AssignStmt& assignment)
    {
        const Type* target = Check(*assignment.Target);

        if (assignment.Op != AssignOp::Assign)
        {
            const bool isConcat = assignment.Op == AssignOp::Add && target->Category == TypeCategory::String;
            if (!target->IsNumeric() && !isConcat && !target->IsError())
            {
                Error(assignment.Location, std::format("Compound assignment needs a number, found '{}'", target->Name));
                (void)Check(*assignment.Value);
                return;
            }
        }

        CheckExpected(*assignment.Value, target);
    }

    void TypeChecker::CheckFor(const ForStmt& loop)
    {
        const Type* iterable = Check(*loop.Iterable);
        const Type* element = m_Types.Error();

        if (iterable->Category == TypeCategory::Range || iterable->Category == TypeCategory::List)
            element = iterable->Element;
        else if (!iterable->IsError())
            Error(loop.Iterable->Location, std::format("Cannot iterate over '{}'", iterable->Name));

        PushScope();
        DeclareLocal(loop.Variable, element, false, loop.Location);
        CheckStatement(*loop.Body);
        PopScope();
    }

    void TypeChecker::CheckReturn(const ReturnStmt& statement)
    {
        const FunctionSymbol* function = m_Context.CurrentFunction;
        if (!function) return;

        const Type* expected = function->ReturnType;

        if (!statement.Value)
        {
            if (expected != m_Types.Void() && !expected->IsError())
                Error(statement.Location, std::format("'{}' must return a value of type '{}'",
                                                      function->Name, expected->Name));
            return;
        }

        if (expected == m_Types.Void())
        {
            Error(statement.Value->Location, std::format("'{}' does not return a value", function->Name));
            (void)Check(*statement.Value);
            return;
        }

        CheckExpected(*statement.Value, expected);
    }

    const Type* TypeChecker::Check(const Expr& expr, const Type* expected)
    {
        const Type* type = CheckKind(expr, expected);
        m_Compilation.m_ExpressionTypes[&expr] = type;
        return type;
    }

    const Type* TypeChecker::CheckExpected(const Expr& expr, const Type* target)
    {
        const Type* actual = Check(expr, target);
        if (!IsAssignable(actual, target))
            Error(expr.Location, std::format("Expected '{}' but found '{}'", target->Name, actual->Name));

        return actual;
    }

    const Type* TypeChecker::CheckValue(const Expr& expr, const std::string_view name)
    {
        const Type* type = Check(expr);

        switch (type->Category)
        {
            case TypeCategory::Null:
                Error(expr.Location, std::format("Cannot infer a type from 'null', write the type, e.g. var {}: Entity? = null", name));
                return m_Types.Error();

            case TypeCategory::Void:
                Error(expr.Location, "This expression has no value");
                return m_Types.Error();

            case TypeCategory::Meta:
                Error(expr.Location, std::format("'{}' is a type, not a value", type->Element->Name));
                return m_Types.Error();

            default:
                return type;
        }
    }

    void TypeChecker::CheckDiscarded(const Expr& expr)
    {
        (void)Check(expr, m_Types.Error());
    }

    const Type* TypeChecker::CheckKind(const Expr& expr, const Type* expected)
    {
        switch (expr.Kind)
        {
            case ExprKind::Literal:    return CheckLiteral(As<LiteralExpr>(expr), expected);
            case ExprKind::Identifier: return TypeOf(ResolveIdentifier(As<IdentifierExpr>(expr)));
            case ExprKind::Unary:      return CheckUnary(As<UnaryExpr>(expr), expected);
            case ExprKind::Binary:     return CheckBinary(As<BinaryExpr>(expr), expected);
            case ExprKind::Range:      return CheckRange(As<RangeExpr>(expr));
            case ExprKind::Cast:       return CheckCast(As<CastExpr>(expr));
            case ExprKind::Member:     return TypeOf(ResolveMember(As<MemberExpr>(expr)));
            case ExprKind::Call:       return CheckCall(As<CallExpr>(expr));
            case ExprKind::Index:      return CheckIndex(As<IndexExpr>(expr));
            case ExprKind::Lambda:     return CheckLambda(As<LambdaExpr>(expr), expected);
            case ExprKind::List:       return CheckList(As<ListExpr>(expr), expected);

            case ExprKind::This:
                if (!m_Context.CurrentType)
                {
                    Error(expr.Location, "'this' is only available inside a type");
                    return m_Types.Error();
                }
                return m_Context.CurrentType->SelfType;

            case ExprKind::InterpolatedString:
                for (const ExprPtr& part : As<InterpolatedStringExpr>(expr).Parts)
                    (void)Check(*part);
                return m_Types.String();
        }

        return m_Types.Error();
    }

    const Type* TypeChecker::CheckLiteral(const LiteralExpr& literal, const Type* expected)
    {
        const Type* wanted = Unwrap(expected);

        switch (literal.Type)
        {
            case LiteralKind::Integer:
            {
                if (wanted && wanted->Category == TypeCategory::Float)
                    return wanted;

                const Type* type = wanted && wanted->Category == TypeCategory::Integer ? wanted : m_I32;
                if (!FitsInteger(literal.IntegerValue, *type))
                    Error(literal.Location, std::format("{} does not fit into '{}'", literal.Text, type->Name));

                return type;
            }

            case LiteralKind::Float:
                return wanted && wanted->Category == TypeCategory::Float ? wanted : m_F32;

            case LiteralKind::String: return m_Types.String();
            case LiteralKind::Bool:   return m_Types.Bool();
            case LiteralKind::Null:   return m_Types.Null();
        }

        return m_Types.Error();
    }

    const Type* TypeChecker::CheckUnary(const UnaryExpr& unary, const Type* expected)
    {
        switch (unary.Op)
        {
            case UnaryOp::Not:
                CheckExpected(*unary.Operand, m_Types.Bool());
                return m_Types.Bool();

            case UnaryOp::Negate:
            {
                const Type* type = Check(*unary.Operand, expected);
                if (type->IsError())
                    return type;

                if (!type->IsNumeric())
                {
                    Error(unary.Location, std::format("Operator '-' needs a number, found '{}'", type->Name));
                    return m_Types.Error();
                }

                if (type->Category == TypeCategory::Integer && !type->IsSigned)
                    Error(unary.Location, std::format("Cannot negate the unsigned type '{}'", type->Name));

                return type;
            }

            case UnaryOp::BitNot:
            {
                const Type* type = Check(*unary.Operand, expected);
                if (!type->IsError() && type->Category != TypeCategory::Integer)
                {
                    Error(unary.Location, std::format("Operator '~' needs an integer, found '{}'", type->Name));
                    return m_Types.Error();
                }

                return type;
            }
        }

        return m_Types.Error();
    }

    std::pair<const Type*, const Type*> TypeChecker::CheckOperands(const Expr& left, const Expr& right,
                                                                   const Type* expected)
    {
        const bool rightFirst = IsNumberLiteral(left) &&
                                (!IsNumberLiteral(right) || (IsFloatLiteral(right) && !IsFloatLiteral(left)));

        if (rightFirst)
        {
            const Type* rightType = Check(right, expected);
            const Type* leftType = Check(left, rightType);
            return { leftType, rightType };
        }

        const Type* leftType = Check(left, expected);
        const Type* rightType = Check(right, leftType);
        return { leftType, rightType };
    }

    const Type* TypeChecker::CheckBinary(const BinaryExpr& binary, const Type* expected)
    {
        switch (binary.Op)
        {
            case BinaryOp::And:
            case BinaryOp::Or:
                CheckExpected(*binary.Left, m_Types.Bool());
                CheckExpected(*binary.Right, m_Types.Bool());
                return m_Types.Bool();

            case BinaryOp::Coalesce:
            {
                const Type* left = Check(*binary.Left);
                if (left->IsError())
                {
                    (void)Check(*binary.Right);
                    return left;
                }

                if (left->Category != TypeCategory::Optional)
                {
                    Warning(binary.Location, std::format("'{}' is never null, '??' is not needed", left->Name));
                    (void)Check(*binary.Right, left);
                    return left;
                }

                const Type* right = Check(*binary.Right, left->Element);
                if (!IsAssignable(right, left))
                {
                    Error(binary.Right->Location, std::format("Expected '{}' but found '{}'",
                                                              left->Element->Name, right->Name));
                }

                const bool mayBeNull = right->Category == TypeCategory::Optional ||
                                       right->Category == TypeCategory::Null;
                return mayBeNull ? left : left->Element;
            }

            case BinaryOp::Equal:
            case BinaryOp::NotEqual:
            {
                const auto [left, right] = CheckOperands(*binary.Left, *binary.Right, nullptr);
                if (!IsAssignable(left, right) && !IsAssignable(right, left))
                    Error(binary.Location, std::format("Cannot compare '{}' with '{}'", left->Name, right->Name));

                return m_Types.Bool();
            }

            case BinaryOp::Less:
            case BinaryOp::LessEqual:
            case BinaryOp::Greater:
            case BinaryOp::GreaterEqual:
            {
                const auto [left, right] = CheckOperands(*binary.Left, *binary.Right, nullptr);
                (void)SameNumeric(binary, left, right, false);
                return m_Types.Bool();
            }

            case BinaryOp::Add:
            {
                const auto [left, right] = CheckOperands(*binary.Left, *binary.Right, expected);
                if (left->Category == TypeCategory::String && right->Category == TypeCategory::String)
                    return m_Types.String();

                return SameNumeric(binary, left, right, false);
            }

            case BinaryOp::Subtract:
            case BinaryOp::Multiply:
            case BinaryOp::Divide:
            case BinaryOp::Remainder:
            {
                const auto [left, right] = CheckOperands(*binary.Left, *binary.Right, expected);
                return SameNumeric(binary, left, right, false);
            }

            case BinaryOp::ShiftLeft:
            case BinaryOp::ShiftRight:
            case BinaryOp::BitAnd:
            case BinaryOp::BitXor:
            case BinaryOp::BitOr:
            {
                const auto [left, right] = CheckOperands(*binary.Left, *binary.Right, expected);
                return SameNumeric(binary, left, right, true);
            }
        }

        return m_Types.Error();
    }

    const Type* TypeChecker::SameNumeric(const BinaryExpr& binary, const Type* left,
                                         const Type* right, const bool integersOnly)
    {
        if (left->IsError() || right->IsError())
            return m_Types.Error();

        const auto fits = [integersOnly](const Type* type)
        {
            return integersOnly ? type->Category == TypeCategory::Integer : type->IsNumeric();
        };

        if (fits(left) && fits(right))
        {
            if (left == right)
                return left;

            Error(binary.Location, std::format("Cannot mix '{}' and '{}', convert one side with 'as'", left->Name, right->Name));
            return m_Types.Error();
        }

        Error(binary.Location, std::format("Operator '{}' cannot be applied to '{}' and '{}'",
                                           OperatorSymbol(binary.Op), left->Name, right->Name));
        return m_Types.Error();
    }

    const Type* TypeChecker::CheckRange(const RangeExpr& range)
    {
        const auto [start, end] = CheckOperands(*range.Start, *range.End, nullptr);
        if (start->IsError() || end->IsError())
            return m_Types.Error();

        if (start->Category != TypeCategory::Integer || start != end)
        {
            Error(range.Location, std::format("A range needs two integers of the same type, found '{}' and '{}'",
                                              start->Name, end->Name));
            return m_Types.Error();
        }

        return m_Types.GetRange(start);
    }

    const Type* TypeChecker::CheckCast(const CastExpr& cast)
    {
        const Type* source = Check(*cast.Operand);
        const Type* target = ResolveType(cast.Type);

        if (source->IsError() || target->IsError())
            return target;

        const bool numeric = source->IsNumeric() && target->IsNumeric();
        const bool enumInteger = (IsEnum(source) && target->Category == TypeCategory::Integer)
                              || (source->Category == TypeCategory::Integer && IsEnum(target));

        if (!numeric && !enumInteger && !IsAssignable(source, target))
            Error(cast.Location, std::format("Cannot convert '{}' to '{}'", source->Name, target->Name));

        return target;
    }

    const Type* TypeChecker::CheckCall(const CallExpr& call)
    {
        const Resolution callee = ResolveCallee(*call.Callee);

        const auto checkArgumentsLoosely = [&]
        {
            for (const Argument& argument : call.Arguments)
                CheckDiscarded(*argument.Value);
        };

        if (!call.TypeArguments.empty())
        {
            Error(call.Location, "Type arguments are not supported here yet");
            checkArgumentsLoosely();
            return m_Types.Error();
        }

        if (callee.TypeName)
            return CheckConstructor(call, *callee.TypeName);

        if (callee.Function)
        {
            CheckArguments(call, callee.Function->Parameters, true);

            const Type* result = callee.Function->ReturnType;
            return callee.ThroughOptional && result != m_Types.Void() ? m_Types.GetOptional(result) : result;
        }

        const Type* type = callee.ResolvedType;
        if (type->IsError())
        {
            checkArgumentsLoosely();
            return type;
        }

        if (type->Category != TypeCategory::Function)
        {
            Error(call.Location, std::format("'{}' cannot be called", type->Name));
            checkArgumentsLoosely();
            return m_Types.Error();
        }

        std::vector<ParameterSymbol> parameters;
        for (const Type* parameter : type->Parameters)
            parameters.push_back({ .ParameterType = parameter });

        CheckArguments(call, parameters, false);
        return callee.ThroughOptional && type->Return != m_Types.Void() ? m_Types.GetOptional(type->Return)
                                                                        : type->Return;
    }

    const Type* TypeChecker::CheckConstructor(const CallExpr& call, TypeSymbol& type)
    {
        const auto fail = [&](std::string message)
        {
            Error(call.Location, std::move(message));

            for (const Argument& argument : call.Arguments)
                CheckDiscarded(*argument.Value);

            return m_Types.Error();
        };

        if (type.Kind == TypeSymbolKind::Enum || type.Kind == TypeSymbolKind::Trait)
            return fail(std::format("'{}' cannot be created, it is a {}", type.Name, KindName(type.Kind)));

        if (type.Kind == TypeSymbolKind::Script)
            return fail(std::format("Scripts cannot be created with a call, add '{}' to an entity instead", type.Name));

        const FunctionSymbol* constructor = nullptr;
        for (const std::unique_ptr<FunctionSymbol>& function : type.Functions)
        {
            if (function->IsConstructor)
                constructor = function.get();
        }

        if (constructor)
            CheckArguments(call, constructor->Parameters, true);
        else if (type.Kind == TypeSymbolKind::Struct)
        {
            std::vector<ParameterSymbol> fields;
            for (FieldSymbol& field : type.Fields)
            {
                if (!field.IsStatic)
                    fields.push_back({ field.Name, FieldTypeOf(type, field), field.Syntax->Initializer != nullptr });
            }

            CheckArguments(call, fields, true);
        }
        else if (type.IsNative)
            return fail(std::format("'{}' cannot be created from scripts", type.Name));
        else
            CheckArguments(call, {}, true);

        return type.SelfType;
    }

    void TypeChecker::CheckArguments(const CallExpr& call, const std::vector<ParameterSymbol>& parameters,
                                     const bool allowNames)
    {
        std::vector<bool> given(parameters.size(), false);
        usize position = 0;
        bool sawNamed = false;

        for (const Argument& argument : call.Arguments)
        {
            const Expr& value = *argument.Value;
            usize index = parameters.size();

            if (!argument.Name.empty())
            {
                sawNamed = true;

                if (!allowNames)
                    Error(value.Location, "Named arguments need a function with parameter names");
                else
                {
                    const auto it = std::ranges::find(parameters, argument.Name, &ParameterSymbol::Name);
                    if (it == parameters.end())
                        Error(value.Location, std::format("There is no parameter named '{}'", argument.Name));
                    else
                        index = static_cast<usize>(it - parameters.begin());
                }
            } else if (sawNamed)
                Error(value.Location, "Positional arguments must come before named ones");
            else if (position >= parameters.size())
                Error(value.Location, std::format("Too many arguments, expected {}", parameters.size()));
            else
                index = position++;

            if (index == parameters.size())
            {
                CheckDiscarded(value);
                continue;
            }

            if (given[index])
                Error(value.Location, std::format("Parameter '{}' is given twice", parameters[index].Name));

            given[index] = true;
            CheckExpected(value, parameters[index].ParameterType);
        }

        for (usize i = 0; i < parameters.size(); i++)
        {
            if (given[i] || parameters[i].HasDefault) continue;

            Error(call.Location, parameters[i].Name.empty()
                                     ? std::format("Missing argument {}", i + 1)
                                     : std::format("Missing argument '{}'", parameters[i].Name));
        }
    }

    const Type* TypeChecker::CheckIndex(const IndexExpr& index)
    {
        const Type* object = Check(*index.Object);
        const Type* key = Check(*index.Index, m_I32);

        if (object->IsError())
            return object;

        if (object->Category != TypeCategory::List)
        {
            Error(index.Location, std::format("'{}' cannot be indexed", object->Name));
            return m_Types.Error();
        }

        if (!key->IsError() && key->Category != TypeCategory::Integer)
            Error(index.Index->Location, std::format("A list index must be an integer, found '{}'", key->Name));

        return object->Element;
    }

    const Type* TypeChecker::CheckLambda(const LambdaExpr& lambda, const Type* expected)
    {
        const bool afterError = expected && expected->IsError();

        const Type* target = Unwrap(expected);
        if (target && target->Category != TypeCategory::Function)
            target = nullptr;

        if (target && target->Parameters.size() != lambda.Parameters.size())
        {
            Error(lambda.Location, std::format("Expected a function with {} parameters, this one has {}",
                                               target->Parameters.size(), lambda.Parameters.size()));
            target = nullptr;
        }

        std::vector<const Type*> parameters;
        PushScope();

        for (usize i = 0; i < lambda.Parameters.size(); i++)
        {
            const LambdaParam& parameter = lambda.Parameters[i];
            const Type* type = nullptr;

            if (parameter.Type)
            {
                type = ResolveType(*parameter.Type);
                if (target && !IsAssignable(target->Parameters[i], type))
                    Error(lambda.Location, std::format("Parameter '{}' should be '{}'", parameter.Name, target->Parameters[i]->Name));
            }
            else if (target)
                type = target->Parameters[i];
            else
            {
                if (!afterError)
                    Error(lambda.Location, std::format("Cannot infer the type of parameter '{}', write it as |{}: Type|", parameter.Name, parameter.Name));

                type = m_Types.Error();
            }

            parameters.push_back(type);
            DeclareLocal(parameter.Name, type, false, lambda.Location);
        }

        const Type* returnType = nullptr;
        if (target && target->Return != m_Types.Void())
        {
            CheckExpected(*lambda.Body, target->Return);
            returnType = target->Return;
        } else
        {
            const Type* body = Check(*lambda.Body);
            returnType = target ? target->Return : body;
        }

        PopScope();
        return m_Types.GetFunction(parameters, returnType);
    }

    const Type* TypeChecker::CheckList(const ListExpr& list, const Type* expected)
    {
        const Type* wanted = Unwrap(expected);
        const Type* element = wanted && wanted->Category == TypeCategory::List ? wanted->Element : nullptr;
        usize first = 0;

        if (!element)
        {
            if (list.Elements.empty())
            {
                Error(list.Location, "Cannot infer the type of an empty list, write the type, e.g. var x: List<i32> = []");
                return m_Types.Error();
            }

            element = Check(*list.Elements.front());
            if (element->Category == TypeCategory::Null)
            {
                Error(list.Location, "Cannot infer the element type from 'null', write the type, e.g. List<Entity?>");
                element = m_Types.Error();
            }

            first = 1;
        }

        for (usize i = first; i < list.Elements.size(); i++)
            CheckExpected(*list.Elements[i], element);

        return element->IsError() ? m_Types.Error() : m_Types.GetList(element);
    }

    TypeChecker::Resolution TypeChecker::ResolveIdentifier(const IdentifierExpr& identifier)
    {
        const std::string_view name = identifier.Name;

        if (const Local* local = FindLocal(name))
            return { .ResolvedType = local->LocalType };

        if (m_Context.CurrentType)
        {
            if (std::optional<Resolution> member = FindMember(*m_Context.CurrentType, name, identifier.Location))
                return *member;
        }

        if (TypeSymbol* type = m_Compilation.FindMutableType(name))
            return { .TypeName = type };

        if (const FunctionSymbol* function = m_Compilation.FindGlobalFunction(name))
            return { .Function = function };

        Error(identifier.Location, std::format("Unknown name '{}'", name));
        return { .ResolvedType = m_Types.Error() };
    }

    TypeChecker::Resolution TypeChecker::ResolveMember(const MemberExpr& member)
    {
        const Type* object = Check(*member.Object);
        if (object->IsError())
            return { .ResolvedType = object };

        bool throughOptional = false;
        if (object->Category == TypeCategory::Optional)
        {
            if (!member.IsOptional)
            {
                Error(member.Location, std::format("'{}' may be null, use '?.' or check it for null first", object->Name));
                return { .ResolvedType = m_Types.Error() };
            }

            object = object->Element;
            throughOptional = true;
        } else if (member.IsOptional)
            Warning(member.Location, std::format("'{}' is never null, '.' is enough", object->Name));

        Resolution resolution = LookupMember(object, member.Name, member.Location);
        if (throughOptional)
        {
            resolution.ThroughOptional = true;

            if (resolution.ResolvedType && resolution.ResolvedType->Category != TypeCategory::Function)
                resolution.ResolvedType = m_Types.GetOptional(resolution.ResolvedType);
        }

        return resolution;
    }

    TypeChecker::Resolution TypeChecker::ResolveCallee(const Expr& callee)
    {
        Resolution resolution;

        if (const auto* identifier = TryAs<IdentifierExpr>(callee))
            resolution = ResolveIdentifier(*identifier);
        else if (const auto* member = TryAs<MemberExpr>(callee))
            resolution = ResolveMember(*member);
        else
            resolution.ResolvedType = Check(callee);

        m_Compilation.m_ExpressionTypes[&callee] = TypeOf(resolution);
        return resolution;
    }

    TypeChecker::Resolution TypeChecker::LookupMember(const Type* object, const std::string_view name,
                                                      const SourceLocation location)
    {
        std::string_view displayName = object->Name;

        switch (object->Category)
        {
            case TypeCategory::Meta:
            {
                TypeSymbol* symbol = object->Symbol;
                displayName = symbol->Name;

                if (symbol->Kind == TypeSymbolKind::Enum)
                {
                    if (std::ranges::contains(symbol->EnumMembers, name))
                        return { .ResolvedType = symbol->SelfType };
                    break;
                }

                if (std::optional<Resolution> found = FindMember(*symbol, name, location))
                {
                    if (!found->IsStatic)
                    {
                        Error(location, std::format("'{}' is not static, it needs an instance of '{}'",
                                                    name, symbol->Name));
                        return { .ResolvedType = m_Types.Error() };
                    }

                    return *found;
                }
                break;
            }

            case TypeCategory::Named:
                if (object->Symbol->Kind != TypeSymbolKind::Enum)
                {
                    if (std::optional<Resolution> found = FindMember(*object->Symbol, name, location))
                        return *found;
                }
                break;

            case TypeCategory::List:
            case TypeCategory::String:
            case TypeCategory::Signal:
                if (std::optional<Resolution> found = FindBuiltinMember(object, name))
                    return *found;
                break;

            default:
                break;
        }

        Error(location, std::format("'{}' has no member '{}'", displayName, name));
        return { .ResolvedType = m_Types.Error() };
    }

    std::optional<TypeChecker::Resolution> TypeChecker::FindMember(TypeSymbol& type, const std::string_view name,
                                                                   const SourceLocation location)
    {
        for (TypeSymbol* owner = &type; owner; owner = owner->Base)
        {
            for (FieldSymbol& field : owner->Fields)
            {
                if (field.Name != name) continue;

                CheckAccess(field.IsPrivate, *owner, name, location);
                return Resolution{ .ResolvedType = FieldTypeOf(*owner, field), .IsStatic = field.IsStatic };
            }

            for (const std::unique_ptr<FunctionSymbol>& function : owner->Functions)
            {
                if (function->Name != name || function->IsConstructor) continue;

                CheckAccess(function->IsPrivate, *owner, name, location);
                return Resolution{ .Function = function.get(), .IsStatic = function->IsStatic };
            }

            for (const SignalSymbol& signal : owner->Signals)
            {
                if (signal.Name == name)
                    return Resolution{ .ResolvedType = SignalType(signal) };
            }
        }

        return std::nullopt;
    }

    std::optional<TypeChecker::Resolution> TypeChecker::FindBuiltinMember(const Type* object,
                                                                          const std::string_view name)
    {
        const Type* voidType = m_Types.Void();
        const auto function = [this](const std::vector<const Type*>& parameters, const Type* returnType)
        {
            return Resolution{ .ResolvedType = m_Types.GetFunction(parameters, returnType) };
        };

        if (object->Category == TypeCategory::List)
        {
            const Type* element = object->Element;

            if (name == "count")    return Resolution{ .ResolvedType = m_I32 };
            if (name == "add")      return function({ element }, voidType);
            if (name == "removeAt") return function({ m_I32 }, voidType);
            if (name == "clear")    return function({}, voidType);
            if (name == "contains") return function({ element }, m_Types.Bool());
            if (name == "first")    return function({}, m_Types.GetOptional(element));
            if (name == "filter")   return function({ m_Types.GetFunction({ element }, m_Types.Bool()) }, object);
        }
        else if (object->Category == TypeCategory::String)
        {
            if (name == "length")
                return Resolution{ .ResolvedType = m_I32 };
        }
        else if (object->Category == TypeCategory::Signal)
        {
            const std::vector<const Type*>& parameters = object->Parameters;

            if (name == "emit")    return function(parameters, voidType);
            if (name == "connect") return function({ m_Types.GetFunction(parameters, voidType) }, voidType);
        }

        return std::nullopt;
    }

    void TypeChecker::CheckAccess(const bool isPrivate, const TypeSymbol& owner,
                                  const std::string_view name, const SourceLocation location)
    {
        if (isPrivate && m_Context.CurrentType != &owner)
            Error(location, std::format("'{}' is private in '{}'", name, owner.Name));
    }

    const Type* TypeChecker::TypeOf(const Resolution& resolution)
    {
        const Type* type = m_Types.Error();

        if (resolution.Function)
            type = FunctionType(*resolution.Function);
        else if (resolution.TypeName)
            type = m_Types.GetMeta(resolution.TypeName->SelfType);
        else if (resolution.ResolvedType)
            type = resolution.ResolvedType;

        if (resolution.ThroughOptional && type->Category == TypeCategory::Function)
            type = m_Types.GetOptional(type);

        return type;
    }

    const Type* TypeChecker::FunctionType(const FunctionSymbol& function)
    {
        std::vector<const Type*> parameters;
        for (const ParameterSymbol& parameter : function.Parameters)
            parameters.push_back(parameter.ParameterType);

        return m_Types.GetFunction(parameters, function.ReturnType);
    }

    const Type* TypeChecker::SignalType(const SignalSymbol& signal)
    {
        std::vector<const Type*> parameters;
        for (const ParameterSymbol& parameter : signal.Parameters)
            parameters.push_back(parameter.ParameterType);

        return m_Types.GetSignal(parameters);
    }

    const Type* TypeChecker::ResolveType(const TypeRef& reference)
    {
        return m_Compilation.ResolveType(*m_Context.File, reference);
    }

    bool TypeChecker::IsAssignable(const Type* from, const Type* to) const
    {
        if (from == to || from->IsError() || to->IsError())
            return true;

        if (to->Category == TypeCategory::Optional)
        {
            if (from->Category == TypeCategory::Null)
                return true;

            const Type* inner = from->Category == TypeCategory::Optional ? from->Element : from;
            return IsAssignable(inner, to->Element);
        }

        if (from->Category == TypeCategory::Named && to->Category == TypeCategory::Named)
        {
            const TypeSymbol& source = *from->Symbol;
            const bool isReference = source.Kind != TypeSymbolKind::Struct && source.Kind != TypeSymbolKind::Enum;
            return isReference && source.DerivesFrom(*to->Symbol);
        }

        return false;
    }

    void TypeChecker::Error(const SourceLocation location, std::string message)
    {
        m_Context.File->Diagnostics.Error(location, 1, std::move(message));
    }

    void TypeChecker::Warning(const SourceLocation location, std::string message)
    {
        m_Context.File->Diagnostics.Warning(location, 1, std::move(message));
    }
}
