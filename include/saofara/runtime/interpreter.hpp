#ifndef SAOFARA_RUNTIME_INTERPRETER_HPP
#define SAOFARA_RUNTIME_INTERPRETER_HPP

#include "saofara/ast/ast.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/runtime/value.hpp"
#include "saofara/runtime/io_host.hpp"
#include "saofara/types/numeric.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace saofara::runtime {

class Interpreter {
public:
    struct Result {
        bool ok = false;
        int exit_code = 0;
        std::vector<diagnostics::Diagnostic> diagnostics;
    };

    Interpreter(const ast::Program& program, std::string source_name);
    Interpreter(
        const ast::Program& program,
        std::string source_name,
        IoHost& io_host
    );

    [[nodiscard]] Result run();

private:
    struct GlobalSlot {
        const ast::GlobalDecl* declaration = nullptr;
        Value value;
        bool initialized = false;
    };

    struct ReturnSignal {
        Value value;
    };

    struct RuntimeFailure {
        diagnostics::Diagnostic diagnostic;
    };

    void prepare_globals();
    void initialize_globals();

    Value eval(ast::Expr& expression);
    [[nodiscard]] Value eval_cast(
        ast::Expr& expression,
        ast::CastExpr& cast
    );
    [[nodiscard]] Value eval_unary(
        ast::Expr& expression,
        ast::UnaryExpr& unary
    );
    [[nodiscard]] Value eval_binary(
        ast::Expr& expression,
        ast::BinaryExpr& binary
    );
    [[nodiscard]] Value eval_call(
        ast::Expr& expression,
        ast::CallExpr& call
    );

    [[nodiscard]] Value apply_arithmetic(
        lexer::TokenType op,
        types::TypeKind operand_kind,
        const Value& left,
        const Value& right,
        support::SourceSpan span
    );
    [[nodiscard]] Value apply_comparison(
        lexer::TokenType op,
        types::TypeKind operand_kind,
        const Value& left,
        const Value& right,
        support::SourceSpan span
    );

    void execute_block(const ast::Block& block, bool create_scope);
    void execute_statement(const ast::Stmt& statement);

    [[nodiscard]] Value call_function(
        const ast::FunctionDecl& function,
        std::vector<Value> arguments,
        support::SourceSpan call_span
    );

    [[nodiscard]] Value lookup_variable(
        std::string_view name,
        support::SourceSpan span
    );
    [[nodiscard]] std::shared_ptr<Value> lookup_local_cell(
        std::string_view name
    );
    [[nodiscard]] Value lookup_raw_variable(
        std::string_view name,
        support::SourceSpan span
    );
    void assign_variable(
        std::string_view name,
        const Value& value,
        support::SourceSpan span
    );

    void push_scope();
    void pop_scope();

    void bump_step(support::SourceSpan span);

    void fail_arithmetic(
        types::ArithmeticError error,
        types::TypeKind operand_kind,
        support::SourceSpan span
    );

    [[noreturn]] void fail(
        std::string_view code,
        std::string message,
        support::SourceSpan span,
        std::string_view explanation
    );

    [[nodiscard]] Value value_from_literal(
        const ast::Type& type,
        const ast::LiteralValue& literal,
        support::SourceSpan span
    );

    [[nodiscard]] Value value_from_constant(
        ast::Expr& expression
    );

    [[nodiscard]] types::IntegerValue to_integer_value(
        const Value& value,
        support::SourceSpan span
    );

private:
    const ast::Program& program_;
    std::string source_name_;
    IoHost* io_host_ = nullptr;\n
    std::vector<GlobalSlot> globals_;
    std::unordered_map<std::string, std::size_t> global_index_;
    std::unordered_map<std::string, const ast::FunctionDecl*> functions_;

    std::vector<std::unordered_map<std::string, std::shared_ptr<Value>>>
    scopes_;

    std::uint64_t steps_ = 0;
    std::size_t call_depth_ = 0;
};

} // namespace saofara::runtime

#endif // SAOFARA_RUNTIME_INTERPRETER_HPP
