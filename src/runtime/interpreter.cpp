#include "saofara/runtime/interpreter.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

#include <utility>

#include "saofara/types/float_conversion.hpp"

namespace saofara::runtime {

namespace {

constexpr std::uint64_t max_steps = 10'000'000;
constexpr std::size_t max_call_depth = 512;

template <typename Cleanup>
class ScopeExit {
public:
    explicit ScopeExit(Cleanup cleanup)
        : cleanup_(std::move(cleanup)) {}

    ScopeExit(const ScopeExit&) = delete;
    ScopeExit& operator=(const ScopeExit&) = delete;

    ~ScopeExit() noexcept {
        cleanup_();
    }

private:
    Cleanup cleanup_;
};

template <typename Cleanup>
ScopeExit(Cleanup) -> ScopeExit<Cleanup>;

} // namespace

Interpreter::Interpreter(
    const ast::Program& program,
    std::string source_name,
    IoHost* io_host
) : program_(program),
    source_name_(std::move(source_name)),
    io_host_(io_host) {
    for (const auto& function : program_.functions) {
        functions_.emplace(function.name, &function);
    }
}

Interpreter::Result Interpreter::run() {
    steps_ = 0;
    call_depth_ = 0;
    scopes_.clear();
    globals_.clear();
    global_index_.clear();

    const ScopeExit run_state([this] {
        scopes_.clear();
        globals_.clear();
        global_index_.clear();
        call_depth_ = 0;
    });

    try {
        prepare_globals();
        initialize_globals();

        const auto iterator = functions_.find("main");

        if (iterator == functions_.end()) {
            fail(
                diagnostics::runtime_codes::missing_entry_point,
                "program has no 'main' function",
                support::SourceSpan{},
                "Add 'fn main() -> i32 { ... }' to define the program entry "
                "point."
            );
        }

        const ast::FunctionDecl& main_function = *iterator->second;
        const Value result = call_function(
            main_function,
            {},
            main_function.name_span
        );

        Result execution;
        execution.ok = true;

        if (result.kind == Value::Kind::SignedInteger) {
            execution.exit_code = static_cast<int>(result.signed_integer);
        } else if (result.kind != Value::Kind::Unit) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "function 'main' produced an invalid return value",
                main_function.name_span,
                "The entry point must return 'i32' or unit."
            );
        }

        return execution;
    } catch (const RuntimeFailure& failure) {
        Result execution;
        execution.ok = false;
        execution.exit_code = 1;
        execution.diagnostics.push_back(failure.diagnostic);
        return execution;
    }
}

void Interpreter::prepare_globals() {
    globals_.clear();
    global_index_.clear();
    globals_.reserve(program_.globals.size());

    for (const auto& declaration : program_.globals) {
        const std::size_t index = globals_.size();

        GlobalSlot slot;
        slot.declaration = &declaration;
        globals_.push_back(std::move(slot));
        global_index_.emplace(declaration.name, index);
    }
}

void Interpreter::initialize_globals() {
    for (auto& slot : globals_) {
        if (!slot.declaration || !slot.declaration->initializer) {
            continue;
        }

        slot.value = eval(*slot.declaration->initializer);
        slot.initialized = true;
    }
}

void Interpreter::push_scope() {
    scopes_.emplace_back();
}

void Interpreter::pop_scope() {
    if (!scopes_.empty()) {
        scopes_.pop_back();
    }
}

void Interpreter::bump_step(support::SourceSpan span) {
    if (steps_ >= max_steps) {
        fail(
            diagnostics::runtime_codes::execution_limit,
            "execution step limit exceeded (" +
                std::to_string(max_steps) + " steps)",
            span,
            "The program may contain an infinite loop or unbounded recursion. "
            "SAOFARA stops execution deterministically instead of hanging."
        );
    }

    ++steps_;
}

void Interpreter::execute_block(
    const ast::Block& block,
    bool create_scope
) {
    if (create_scope) {
        push_scope();
    }

    const ScopeExit block_scope([this, create_scope] {
        if (create_scope) {
            pop_scope();
        }
    });

    for (const auto& statement : block.statements) {
        execute_statement(*statement);
    }
}

void Interpreter::execute_statement(const ast::Stmt& statement) {
    bump_step(statement.span);

    if (const auto* declaration = std::get_if<ast::LetStmt>(&statement.node)) {
        if (!declaration->initializer) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "variable declaration without an initializer",
                declaration->name_span,
                "This is an internal compiler error."
            );
        }

        const Value value = eval(*declaration->initializer);

        if (scopes_.empty()) {
            push_scope();
        }

        scopes_.back()[declaration->name] =
            std::make_shared<Value>(std::move(value));
        return;
    }

    if (const auto* assignment = std::get_if<ast::AssignStmt>(&statement.node)) {
        if (!assignment->value) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "assignment without a value",
                statement.span,
                "This is an internal compiler error."
            );
        }

        const Value value = eval(*assignment->value);
        assign_variable(assignment->name, value, assignment->name_span);
        return;
    }

    if (const auto* return_statement =
            std::get_if<ast::ReturnStmt>(&statement.node)) {
        Value value = Value::unit();

        if (return_statement->value) {
            value = eval(*return_statement->value);
        }

        throw ReturnSignal{std::move(value)};
    }

    if (const auto* if_statement = std::get_if<ast::IfStmt>(&statement.node)) {
        const Value condition = eval(*if_statement->condition);

        if (condition.kind != Value::Kind::Bool) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "non-boolean condition reached the interpreter",
                if_statement->condition->span,
                "This is an internal compiler error."
            );
        }

        if (condition.boolean) {
            if (if_statement->then_block) {
                execute_block(*if_statement->then_block, true);
            }
        } else if (if_statement->else_block) {
            execute_block(*if_statement->else_block, true);
        }

        return;
    }

    if (const auto* while_statement =
            std::get_if<ast::WhileStmt>(&statement.node)) {
        while (true) {
            const Value condition = eval(*while_statement->condition);

            if (condition.kind != Value::Kind::Bool) {
                fail(
                    diagnostics::runtime_codes::internal_error,
                    "non-boolean loop condition reached the interpreter",
                    while_statement->condition->span,
                    "This is an internal compiler error."
                );
            }

            if (!condition.boolean) {
                break;
            }

            execute_block(*while_statement->body, true);
        }

        return;
    }

    if (const auto* expression_statement =
            std::get_if<ast::ExprStmt>(&statement.node)) {
        eval(*expression_statement->expression);
        return;
    }

    if (const auto* block_statement = std::get_if<ast::BlockStmt>(
            &statement.node)) {
        execute_block(*block_statement->block, true);
        return;
    }
}

Value Interpreter::eval(ast::Expr& expression) {
    bump_step(expression.span);

    if (expression.constant.has_value()) {
        return value_from_constant(expression);
    }

    if (auto* cast = std::get_if<ast::CastExpr>(&expression.node)) {
        return eval_cast(expression, *cast);
    }

    if (auto* unary = std::get_if<ast::UnaryExpr>(&expression.node)) {
        return eval_unary(expression, *unary);
    }

    if (auto* binary = std::get_if<ast::BinaryExpr>(&expression.node)) {
        return eval_binary(expression, *binary);
    }

    if (auto* call = std::get_if<ast::CallExpr>(&expression.node)) {
        return eval_call(expression, *call);
    }

    if (auto* tuple = std::get_if<ast::TupleLiteralExpr>(&expression.node)) {
        std::vector<Value> elements;
        elements.reserve(tuple->elements.size());

        for (auto& element : tuple->elements) {
            elements.push_back(eval(*element));
        }

        return Value::make_tuple(std::move(elements));
    }

    if (auto* access = std::get_if<ast::TupleAccessExpr>(&expression.node)) {
        if (!access->base) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "tuple field access has no base expression",
                expression.span,
                "This is an internal compiler error."
            );
        }

        const Value base = eval(*access->base);

        if (base.kind != Value::Kind::Tuple ||
            access->index >= base.tuple.size()) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "invalid tuple field access reached the interpreter",
                expression.span,
                "This is an internal compiler error."
            );
        }

        return base.tuple[access->index];
    }

    if (auto* array = std::get_if<ast::ArrayLiteralExpr>(&expression.node)) {
        std::vector<Value> elements;
        elements.reserve(array->elements.size());

        for (auto& element : array->elements) {
            elements.push_back(eval(*element));
        }

        return Value::make_array(std::move(elements));
    }

    if (auto* access = std::get_if<ast::ArrayAccessExpr>(&expression.node)) {
        if (!access->base || !access->index) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "array access has a missing expression",
                expression.span,
                "This is an internal compiler error."
            );
        }

        const Value base = eval(*access->base);

        if (base.kind != Value::Kind::Array) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "invalid array value reached the interpreter",
                expression.span,
                "This is an internal compiler error."
            );
        }

        const Value index_value = eval(*access->index);
        const types::IntegerValue index = to_integer_value(
            index_value,
            access->index->span
        );

        std::size_t position = 0;
        bool out_of_bounds = false;

        if (index.is_unsigned) {
            out_of_bounds = index.unsigned_value >= base.array.size();
            position = static_cast<std::size_t>(index.unsigned_value);
        } else {
            out_of_bounds = index.signed_value < 0 ||
                static_cast<std::uint64_t>(index.signed_value) >=
                    base.array.size();
            position = static_cast<std::size_t>(index.signed_value);
        }

        if (out_of_bounds) {
            fail(
                diagnostics::runtime_codes::bounds_check,
                "array index is out of bounds",
                access->index->span,
                "Indices are zero-based and must be less than the array "
                "length."
            );
        }

        return base.array[position];
    }

    if (auto* literal = std::get_if<ast::StructLiteralExpr>(
            &expression.node)) {
        const ast::Type& type = expression.type;

        if (type.kind != types::TypeKind::Struct ||
            type.elements.size() != type.field_names.size()) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "struct literal has no resolved type",
                expression.span,
                "This is an internal compiler error."
            );
        }

        std::vector<Value> fields(type.elements.size(), Value::unit());

        for (auto& field : literal->fields) {
            const auto position = std::find(
                type.field_names.begin(),
                type.field_names.end(),
                field.name
            );

            if (position == type.field_names.end() || !field.value) {
                fail(
                    diagnostics::runtime_codes::internal_error,
                    "invalid struct literal reached the interpreter",
                    expression.span,
                    "This is an internal compiler error."
                );
            }

            const std::size_t index = static_cast<std::size_t>(
                std::distance(type.field_names.begin(), position)
            );
            fields[index] = eval(*field.value);
        }

        return Value::make_struct(std::move(fields));
    }

    if (auto* variant = std::get_if<ast::EnumVariantExpr>(&expression.node)) {
        std::vector<Value> payload;
        payload.reserve(variant->arguments.size());
        for (auto& argument : variant->arguments) {
            if (!argument) {
                fail(diagnostics::runtime_codes::internal_error,
                     "enum variant has a missing payload expression",
                     expression.span,
                     "This is an internal compiler error.");
            }
            payload.push_back(eval(*argument));
        }
        return Value::make_enum(
            variant->enum_name, variant->variant, std::move(payload));
    }

    if (auto* match = std::get_if<ast::MatchExpr>(&expression.node)) {
        if (!match->scrutinee) {
            fail(diagnostics::runtime_codes::internal_error,
                 "match expression has no scrutinee", expression.span,
                 "This is an internal compiler error.");
        }
        const Value scrutinee = eval(*match->scrutinee);
        if (scrutinee.kind != Value::Kind::Enum) {
            fail(diagnostics::runtime_codes::internal_error,
                 "non-enum value reached enum pattern matching",
                 match->scrutinee->span,
                 "Semantic analysis must reject non-enum match expressions.");
        }

        const auto matches = [&](const auto& self, const ast::Pattern& pattern,
                                 const Value& value) -> bool {
            switch (pattern.kind) {
                case ast::Pattern::Kind::Wildcard:
                    return true;
                case ast::Pattern::Kind::Binding:
                    if (scopes_.empty()) push_scope();
                    scopes_.back()[pattern.name] =
                        std::make_shared<Value>(value);
                    return true;
                case ast::Pattern::Kind::Variant:
                    if (value.kind != Value::Kind::Enum ||
                        value.enum_name != pattern.name ||
                        value.enum_variant != pattern.variant ||
                        value.enum_payload.size() != pattern.subpatterns.size()) {
                        return false;
                    }
                    for (std::size_t i = 0; i < pattern.subpatterns.size(); ++i) {
                        if (!pattern.subpatterns[i] ||
                            !self(self, *pattern.subpatterns[i],
                                  value.enum_payload[i])) return false;
                    }
                    return true;
            }
            return false;
        };

        for (const auto& arm : match->arms) {
            if (!arm.pattern || !arm.body) continue;
            push_scope();
            const ScopeExit arm_scope([this] {
                pop_scope();
            });

            if (matches(matches, *arm.pattern, scrutinee)) {
                return eval(*arm.body);
            }
        }
        fail(diagnostics::runtime_codes::internal_error,
             "exhaustive match had no matching arm", expression.span,
             "Semantic analysis must guarantee exhaustive enum patterns.");
    }

    if (auto* access = std::get_if<ast::FieldAccessExpr>(&expression.node)) {
        if (!access->base) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "field access has no base expression",
                expression.span,
                "This is an internal compiler error."
            );
        }

        const ast::Type& base_type = access->base->type;

        if (base_type.kind != types::TypeKind::Struct ||
            base_type.field_names.size() != base_type.elements.size()) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "field access has no resolved struct type",
                expression.span,
                "This is an internal compiler error."
            );
        }

        const auto position = std::find(
            base_type.field_names.begin(),
            base_type.field_names.end(),
            access->field
        );

        if (position == base_type.field_names.end()) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "field access names an unresolved field",
                access->field_span,
                "This is an internal compiler error."
            );
        }

        const std::size_t index = static_cast<std::size_t>(
            std::distance(base_type.field_names.begin(), position)
        );
        const Value base = eval(*access->base);

        if (base.kind != Value::Kind::Struct ||
            index >= base.structure.size()) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "invalid struct field access reached the interpreter",
                expression.span,
                "This is an internal compiler error."
            );
        }

        return base.structure[index];
    }

    if (auto* borrow_expression = std::get_if<ast::BorrowExpr>(
            &expression.node)) {
        if (auto cell = lookup_local_cell(borrow_expression->name)) {
            return Value::make_reference(
                std::move(cell),
                borrow_expression->mutable_
            );
        }

        return lookup_variable(borrow_expression->name, expression.span);
    }

    if (auto* move_expression = std::get_if<ast::MoveExpr>(
            &expression.node)) {
        return lookup_raw_variable(move_expression->name, expression.span);
    }

    if (auto* identifier = std::get_if<ast::IdentifierExpr>(&expression.node)) {
        return lookup_variable(identifier->name, expression.span);
    }

    if (std::holds_alternative<ast::IntegerLiteralExpr>(expression.node) ||
        std::holds_alternative<ast::FloatLiteralExpr>(expression.node) ||
        std::holds_alternative<ast::StringLiteralExpr>(expression.node) ||
        std::holds_alternative<ast::BoolLiteralExpr>(expression.node)) {
        fail(
            diagnostics::runtime_codes::internal_error,
            "literal without a resolved constant value",
            expression.span,
            "This is an internal compiler error."
        );
    }

    fail(
        diagnostics::runtime_codes::internal_error,
        "unknown expression node in the interpreter",
        expression.span,
        "This is an internal compiler error."
    );
}


Value Interpreter::eval_cast(
    ast::Expr& expression,
    ast::CastExpr& cast
) {
    if (!cast.operand || !types::is_numeric(cast.operand->type.kind) ||
        !types::is_numeric(cast.target_type.kind)) {
        fail(
            diagnostics::runtime_codes::internal_error,
            "invalid numeric cast reached the interpreter",
            expression.span,
            "Semantic analysis must reject casts with non-numeric source or target types."
        );
    }

    const types::TypeKind source_kind = cast.operand->type.kind;
    const types::TypeKind target_kind = cast.target_type.kind;
    const Value source = dereference(eval(*cast.operand));
    const std::string source_name(types::type_name(source_kind));
    const std::string target_name(types::type_name(target_kind));
    const auto conversion_failed = [&]() -> void {
        fail(
            diagnostics::numeric_codes::conversion_failed,
            "cannot convert '" + source_name + "' to '" + target_name +
                "' at runtime",
            expression.span,
            "Checked numeric conversions reject values that are not representable "
            "in the target type. No wrapping, saturation, or fabricated value is used."
        );
    };

    if (types::is_integer(source_kind) && types::is_integer(target_kind)) {
        const auto converted = types::checked_convert_integer(
            source_kind,
            target_kind,
            to_integer_value(source, expression.span)
        );

        if (!converted.ok) {
            conversion_failed();
        }

        if (types::is_unsigned_integer(target_kind)) {
            return Value::make_unsigned(converted.value.unsigned_value);
        }

        return Value::make_signed(converted.value.signed_value);
    }

    if (types::is_integer(source_kind) && types::is_float(target_kind)) {
        double converted = 0.0;

        if (source.kind == Value::Kind::UnsignedInteger) {
            converted = static_cast<double>(source.unsigned_integer);
        } else if (source.kind == Value::Kind::SignedInteger) {
            converted = static_cast<double>(source.signed_integer);
        } else {
            fail(
                diagnostics::runtime_codes::internal_error,
                "integer cast received a non-integer runtime value",
                expression.span,
                "This is an internal compiler error."
            );
        }

        if (target_kind == types::TypeKind::F32) {
            converted = static_cast<double>(static_cast<float>(converted));
        }

        return Value::make_float(converted);
    }

    if (types::is_float(source_kind) && types::is_integer(target_kind)) {
        if (source.kind != Value::Kind::Float || !std::isfinite(source.floating)) {
            conversion_failed();
        }

        const bool signed_target = types::is_signed_integer(target_kind);
        if (!signed_target && source.floating < 0.0) {
            conversion_failed();
        }

        const long double truncated = std::trunc(
            static_cast<long double>(source.floating)
        );
        int width = 0;

        switch (target_kind) {
            case types::TypeKind::I8:
            case types::TypeKind::U8: width = 8; break;
            case types::TypeKind::I16:
            case types::TypeKind::U16: width = 16; break;
            case types::TypeKind::I32:
            case types::TypeKind::U32: width = 32; break;
            case types::TypeKind::I64:
            case types::TypeKind::U64: width = 64; break;
            default:
                conversion_failed();
        }

        const long double exclusive_limit = std::ldexp(1.0L, signed_target
            ? width - 1 : width);
        if (signed_target) {
            if (truncated < -exclusive_limit || truncated >= exclusive_limit) {
                conversion_failed();
            }
            return Value::make_signed(static_cast<std::int64_t>(truncated));
        }

        if (truncated < 0.0L || truncated >= exclusive_limit) {
            conversion_failed();
        }
        return Value::make_unsigned(static_cast<std::uint64_t>(truncated));
    }

    if (types::is_float(source_kind) && types::is_float(target_kind)) {
        if (source.kind != Value::Kind::Float) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "floating-point cast received a non-floating runtime value",
                expression.span,
                "This is an internal compiler error."
            );
        }

        const auto converted = types::checked_convert_float(
            source_kind,
            target_kind,
            source.floating
        );

        if (!converted.ok) {
            conversion_failed();
        }

        return Value::make_float(converted.value);
    }

    conversion_failed();
    return Value::unit();
}

Value Interpreter::eval_unary(
    ast::Expr& expression,
    ast::UnaryExpr& unary
) {
    const Value operand = eval(*unary.operand);

    if (unary.op == lexer::TokenType::Bang) {
        if (operand.kind != Value::Kind::Bool) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "logical negation received a non-boolean value",
                expression.span,
                "This is an internal compiler error."
            );
        }

        return Value::make_bool(!operand.boolean);
    }

    if (unary.op == lexer::TokenType::Minus) {
        if (types::is_signed_integer(expression.type.kind)) {
            const types::ArithmeticResult result = types::checked_negate(
                expression.type.kind,
                to_integer_value(operand, expression.span)
            );

            if (!result.ok) {
                fail_arithmetic(result.error, expression.type.kind, expression.span);
            }

            return Value::make_signed(result.value.signed_value);
        }

        if (types::is_float(expression.type.kind)) {
            double value = -operand.floating;

            if (expression.type.kind == types::TypeKind::F32) {
                value = static_cast<double>(static_cast<float>(value));
            }

            return Value::make_float(value);
        }
    }

    fail(
        diagnostics::runtime_codes::internal_error,
        "invalid unary operation reached the interpreter",
        expression.span,
        "This is an internal compiler error."
    );
}

Value Interpreter::eval_binary(
    ast::Expr& expression,
    ast::BinaryExpr& binary
) {
    if (binary.op == lexer::TokenType::AndAnd ||
        binary.op == lexer::TokenType::OrOr) {
        const Value left = eval(*binary.left);

        if (left.kind != Value::Kind::Bool) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "logical operator received a non-boolean value",
                expression.span,
                "This is an internal compiler error."
            );
        }

        if (binary.op == lexer::TokenType::AndAnd && !left.boolean) {
            return Value::make_bool(false);
        }

        if (binary.op == lexer::TokenType::OrOr && left.boolean) {
            return Value::make_bool(true);
        }

        const Value right = eval(*binary.right);

        if (right.kind != Value::Kind::Bool) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "logical operator received a non-boolean value",
                expression.span,
                "This is an internal compiler error."
            );
        }

        if (binary.op == lexer::TokenType::AndAnd) {
            return Value::make_bool(left.boolean && right.boolean);
        }

        return Value::make_bool(left.boolean || right.boolean);
    }

    const Value left = dereference(eval(*binary.left));
    const Value right = dereference(eval(*binary.right));

    if (binary.op == lexer::TokenType::Plus ||
        binary.op == lexer::TokenType::Minus ||
        binary.op == lexer::TokenType::Star ||
        binary.op == lexer::TokenType::Slash ||
        binary.op == lexer::TokenType::Percent) {
        return apply_arithmetic(
            binary.op,
            expression.type.kind,
            left,
            right,
            expression.span
        );
    }

    return apply_comparison(
        binary.op,
        binary.left->type.kind,
        left,
        right,
        expression.span
    );
}

Value Interpreter::apply_arithmetic(
    lexer::TokenType op,
    types::TypeKind operand_kind,
    const Value& left,
    const Value& right,
    support::SourceSpan span
) {
    if (types::is_integer(operand_kind)) {
        const types::IntegerValue left_value = to_integer_value(left, span);
        const types::IntegerValue right_value = to_integer_value(right, span);

        types::ArithmeticResult result;

        switch (op) {
            case lexer::TokenType::Plus:
                result = types::checked_add(operand_kind, left_value, right_value);
                break;
            case lexer::TokenType::Minus:
                result =
                    types::checked_subtract(operand_kind, left_value, right_value);
                break;
            case lexer::TokenType::Star:
                result =
                    types::checked_multiply(operand_kind, left_value, right_value);
                break;
            case lexer::TokenType::Slash:
                result =
                    types::checked_divide(operand_kind, left_value, right_value);
                break;
            case lexer::TokenType::Percent:
                result =
                    types::checked_remainder(operand_kind, left_value, right_value);
                break;
            default:
                fail(
                    diagnostics::runtime_codes::internal_error,
                    "invalid arithmetic operator",
                    span,
                    "This is an internal compiler error."
                );
        }

        if (!result.ok) {
            fail_arithmetic(result.error, operand_kind, span);
        }

        if (types::is_unsigned_integer(operand_kind)) {
            return Value::make_unsigned(result.value.unsigned_value);
        }

        return Value::make_signed(result.value.signed_value);
    }

    if (types::is_float(operand_kind)) {
        double value = 0.0;

        switch (op) {
            case lexer::TokenType::Plus:
                value = left.floating + right.floating;
                break;
            case lexer::TokenType::Minus:
                value = left.floating - right.floating;
                break;
            case lexer::TokenType::Star:
                value = left.floating * right.floating;
                break;
            case lexer::TokenType::Slash:
                value = left.floating / right.floating;
                break;
            default:
                fail(
                    diagnostics::runtime_codes::internal_error,
                    "invalid floating-point operator",
                    span,
                    "This is an internal compiler error."
                );
        }

        if (operand_kind == types::TypeKind::F32) {
            value = static_cast<double>(static_cast<float>(value));
        }

        return Value::make_float(value);
    }

    fail(
        diagnostics::runtime_codes::internal_error,
        "arithmetic applied to a non-numeric value",
        span,
        "This is an internal compiler error."
    );
}

Value Interpreter::apply_comparison(
    lexer::TokenType op,
    types::TypeKind operand_kind,
    const Value& left,
    const Value& right,
    support::SourceSpan span
) {
    bool equal = false;
    bool less = false;
    bool greater = false;

    if (operand_kind == types::TypeKind::Bool) {
        if (left.kind != Value::Kind::Bool ||
            right.kind != Value::Kind::Bool) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "boolean comparison received a non-boolean value",
                span,
                "This is an internal compiler error."
            );
        }

        equal = left.boolean == right.boolean;
    } else if (types::is_signed_integer(operand_kind)) {
        equal = left.signed_integer == right.signed_integer;
        less = left.signed_integer < right.signed_integer;
        greater = left.signed_integer > right.signed_integer;
    } else if (types::is_unsigned_integer(operand_kind)) {
        equal = left.unsigned_integer == right.unsigned_integer;
        less = left.unsigned_integer < right.unsigned_integer;
        greater = left.unsigned_integer > right.unsigned_integer;
    } else if (types::is_float(operand_kind)) {
        equal = left.floating == right.floating;
        less = left.floating < right.floating;
        greater = left.floating > right.floating;
    } else if (operand_kind == types::TypeKind::Str ||
               types::is_reference(operand_kind)) {
        equal = left.string == right.string;
    } else {
        fail(
            diagnostics::runtime_codes::internal_error,
            "comparison applied to an unsupported type",
            span,
            "This is an internal compiler error."
        );
    }

    switch (op) {
        case lexer::TokenType::EqualEqual:
            return Value::make_bool(equal);
        case lexer::TokenType::BangEqual:
            return Value::make_bool(!equal);
        case lexer::TokenType::Less:
            return Value::make_bool(less);
        case lexer::TokenType::LessEqual:
            return Value::make_bool(less || equal);
        case lexer::TokenType::Greater:
            return Value::make_bool(greater);
        case lexer::TokenType::GreaterEqual:
            return Value::make_bool(greater || equal);
        default:
            fail(
                diagnostics::runtime_codes::internal_error,
                "invalid comparison operator",
                span,
                "This is an internal compiler error."
            );
    }
}

Value Interpreter::eval_call(
    ast::Expr& expression,
    ast::CallExpr& call
) {
    const bool is_print = call.callee == "print";
    const bool is_println = call.callee == "println";
    const bool is_print_i32 = call.callee == "print_i32";

    if (is_print || is_println || is_print_i32) {
        if (!io_host_) {
            fail(
                diagnostics::runtime_codes::io_error,
                "standard output is unavailable",
                call.callee_span,
                "Run the interpreter with an explicitly configured IoHost."
            );
        }

        if (call.arguments.size() != 1 || !call.arguments.front()) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "invalid argument list for output builtin",
                expression.span,
                "Semantic analysis must validate builtin argument counts."
            );
        }

        Value argument = dereference(eval(*call.arguments.front()));
        std::string output;

        if (is_print_i32) {
            if (argument.kind != Value::Kind::SignedInteger ||
                call.arguments.front()->type.kind != types::TypeKind::I32) {
                fail(
                    diagnostics::runtime_codes::internal_error,
                    "print_i32 received a non-i32 value",
                    expression.span,
                    "Semantic analysis must enforce the print_i32(i32) signature."
                );
            }
            output = std::to_string(argument.signed_integer);
        } else {
            if (argument.kind != Value::Kind::String) {
                fail(
                    diagnostics::runtime_codes::internal_error,
                    "print builtin received a non-string value",
                    expression.span,
                    "Semantic analysis must enforce the print(&str) signature."
                );
            }
            output = argument.string;
            if (is_println) {
                output.push_back('\n');
            }
        }

        if (!is_print_i32 && !is_valid_utf8(output)) {
            fail(
                diagnostics::runtime_codes::io_error,
                "standard output contains invalid UTF-8",
                expression.span,
                "SAOFARA text output must be well-formed UTF-8."
            );
        }

        const IoWriteResult written =
            write_all(*io_host_, IoStream::Stdout, output);
        if (written.status != IoStatus::Success) {
            fail(
                diagnostics::runtime_codes::io_error,
                "standard output write failed",
                expression.span,
                written.error.empty()
                    ? "The output host could not complete the write."
                    : written.error
            );
        }
        return Value::unit();
    }

    const auto iterator = functions_.find(call.callee);
    if (iterator == functions_.end()) {
        fail(
            diagnostics::runtime_codes::internal_error,
            "call to unknown function '" + call.callee + "'",
            call.callee_span,
            "This is an internal compiler error."
        );
    }

    std::vector<Value> arguments;
    arguments.reserve(call.arguments.size());
    for (auto& argument : call.arguments) {
        arguments.push_back(eval(*argument));
    }
    return call_function(*iterator->second, std::move(arguments), expression.span);
}

Value Interpreter::call_function(
    const ast::FunctionDecl& function,
    std::vector<Value> arguments,
    support::SourceSpan call_span
) {
    if (call_depth_ >= max_call_depth) {
        fail(
            diagnostics::runtime_codes::stack_exhaustion,
            "call depth limit exceeded (" +
                std::to_string(max_call_depth) + " frames)",
            call_span,
            "The program recurses deeper than the runtime permits. "
            "SAOFARA reports stack exhaustion instead of corrupting memory."
        );
    }

    ++call_depth_;
    const std::size_t base_scope = scopes_.size();
    const ScopeExit call_frame([this, base_scope] {
        scopes_.resize(base_scope);
        --call_depth_;
    });
    push_scope();

    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        scopes_.back()[function.parameters[index].name] =
            std::make_shared<Value>(std::move(arguments[index]));
    }

    for (const auto& contract : function.contracts) {
        if (contract.kind != ast::ContractKind::Requires ||
            !contract.condition) {
            continue;
        }

        const Value condition = eval(*contract.condition);

        if (condition.kind != Value::Kind::Bool) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "non-boolean precondition reached the interpreter",
                contract.condition->span,
                "This is an internal compiler error."
            );
        }

        if (!condition.boolean) {
            fail(
                diagnostics::runtime_codes::contract_violation,
                "precondition failed in function '" + function.name + "'",
                contract.span,
                "The caller must satisfy every 'requires' clause before the "
                "function body executes."
            );
        }
    }

    Value result = Value::unit();

    try {
        execute_block(*function.body, false);
    } catch (const ReturnSignal& signal) {
        result = signal.value;
    }

    bool has_ensures = false;

    for (const auto& contract : function.contracts) {
        if (contract.kind == ast::ContractKind::Ensures) {
            has_ensures = true;
            break;
        }
    }

    if (has_ensures) {
        scopes_.back()["result"] = std::make_shared<Value>(result);

        for (const auto& contract : function.contracts) {
            if (contract.kind != ast::ContractKind::Ensures ||
                !contract.condition) {
                continue;
            }

            const Value condition = eval(*contract.condition);

            if (condition.kind != Value::Kind::Bool) {
                fail(
                    diagnostics::runtime_codes::internal_error,
                    "non-boolean postcondition reached the interpreter",
                    contract.condition->span,
                    "This is an internal compiler error."
                );
            }

            if (!condition.boolean) {
                fail(
                    diagnostics::runtime_codes::contract_violation,
                    "postcondition failed in function '" + function.name + "'",
                    contract.span,
                    "Every 'ensures' clause must hold for the value returned "
                    "by the function."
                );
            }
        }
    }

    return result;
}

std::shared_ptr<Value> Interpreter::lookup_local_cell(std::string_view name) {
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        const auto iterator = scope->find(std::string(name));

        if (iterator != scope->end()) {
            return iterator->second;
        }
    }

    return nullptr;
}

Value Interpreter::lookup_raw_variable(
    std::string_view name,
    support::SourceSpan span
) {
    if (const auto cell = lookup_local_cell(name)) {
        return *cell;
    }

    const auto iterator = global_index_.find(std::string(name));

    if (iterator != global_index_.end()) {
        const GlobalSlot& slot = globals_[iterator->second];

        if (!slot.initialized) {
            fail(
                diagnostics::runtime_codes::internal_error,
                "global variable '" + std::string(name) +
                    "' is used before initialization",
                span,
                "Global initializers run in source order. A function called "
                "from an initializer cannot read a later global variable."
            );
        }

        return slot.value;
    }

    fail(
        diagnostics::runtime_codes::internal_error,
        "unknown variable '" + std::string(name) + "'",
        span,
        "This is an internal compiler error."
    );
}

Value Interpreter::lookup_variable(
    std::string_view name,
    support::SourceSpan span
) {
    return dereference(lookup_raw_variable(name, span));
}

void Interpreter::assign_variable(
    std::string_view name,
    const Value& value,
    support::SourceSpan span
) {
    if (const auto cell = lookup_local_cell(name)) {
        if (cell->kind == Value::Kind::Reference) {
            if (!assign_through_reference(*cell, value)) {
                fail(
                    diagnostics::ownership_codes::invalid_borrow,
                    "write through an invalid or immutable reference",
                    span,
                    "Only a live mutable reference may be used to modify its "
                    "referent."
                );
            }
        } else {
            *cell = value;
        }

        return;
    }

    const auto iterator = global_index_.find(std::string(name));

    if (iterator != global_index_.end()) {
        GlobalSlot& slot = globals_[iterator->second];
        slot.value = value;
        slot.initialized = true;
        return;
    }

    fail(
        diagnostics::runtime_codes::internal_error,
        "assignment to unknown variable '" + std::string(name) + "'",
        span,
        "This is an internal compiler error."
    );
}

void Interpreter::fail_arithmetic(
    types::ArithmeticError error,
    types::TypeKind operand_kind,
    support::SourceSpan span
) {
    const std::string type_text =
        std::string(types::type_name(operand_kind));

    switch (error) {
        case types::ArithmeticError::Overflow:
            fail(
                diagnostics::numeric_codes::overflow,
                "integer overflow in '" + type_text + "' expression",
                span,
                "Checked integer arithmetic stops execution instead of "
                "silently wrapping the result."
            );
            break;
        case types::ArithmeticError::Underflow:
            fail(
                diagnostics::numeric_codes::underflow,
                "integer underflow in '" + type_text + "' expression",
                span,
                "The result is below the minimum value of the declared "
                "integer type."
            );
            break;
        case types::ArithmeticError::DivisionByZero:
            fail(
                diagnostics::numeric_codes::division_by_zero,
                "division by zero",
                span,
                "Integer division by zero is invalid and terminates execution."
            );
            break;
        case types::ArithmeticError::RemainderByZero:
            fail(
                diagnostics::numeric_codes::remainder_by_zero,
                "remainder by zero",
                span,
                "Integer remainder by zero is invalid and terminates execution."
            );
            break;
        case types::ArithmeticError::None:
            break;
    }
}

void Interpreter::fail(
    std::string_view code,
    std::string message,
    support::SourceSpan span,
    std::string_view explanation
) {
    throw RuntimeFailure{diagnostics::make_diagnostic(
        code,
        diagnostics::Severity::Error,
        diagnostics::Phase::Runtime,
        message,
        source_name_,
        span,
        explanation
    )};
}

Value Interpreter::value_from_literal(
    const ast::Type& type,
    const ast::LiteralValue& literal,
    support::SourceSpan span
) {
    switch (literal.kind) {
        case ast::LiteralValue::Kind::Bool:
            return Value::make_bool(literal.boolean);
        case ast::LiteralValue::Kind::SignedInteger:
            return Value::make_signed(literal.signed_integer);
        case ast::LiteralValue::Kind::UnsignedInteger:
            return Value::make_unsigned(literal.unsigned_integer);
        case ast::LiteralValue::Kind::Float: {
            double value = literal.floating;

            if (type.kind == types::TypeKind::F32) {
                value = static_cast<double>(static_cast<float>(value));
            }

            return Value::make_float(value);
        }
        case ast::LiteralValue::Kind::String:
            return Value::make_string(literal.string);
        case ast::LiteralValue::Kind::None:
            break;
    }

    fail(
        diagnostics::runtime_codes::internal_error,
        "literal without a value",
        span,
        "This is an internal compiler error."
    );
}

Value Interpreter::value_from_constant(ast::Expr& expression) {
    return value_from_literal(
        expression.type,
        expression.constant,
        expression.span
    );
}

types::IntegerValue Interpreter::to_integer_value(
    const Value& value,
    support::SourceSpan span
) {
    if (value.kind == Value::Kind::UnsignedInteger) {
        return types::IntegerValue{true, 0, value.unsigned_integer};
    }

    if (value.kind == Value::Kind::SignedInteger) {
        return types::IntegerValue{false, value.signed_integer, 0};
    }

    fail(
        diagnostics::runtime_codes::internal_error,
        "expected an integer runtime value",
        span,
        "This is an internal compiler error."
    );
}

} // namespace saofara::runtime
