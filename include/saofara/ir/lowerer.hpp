#ifndef SAOFARA_IR_LOWERER_HPP
#define SAOFARA_IR_LOWERER_HPP

#include "saofara/ast/ast.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/ir/ir.hpp"

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace saofara::ir {

struct LoweringResult {
    bool ok = false;
    Module module;
    std::vector<diagnostics::Diagnostic> diagnostics;
};

class Lowerer {
public:
    explicit Lowerer(const ast::Program& program);

    [[nodiscard]] LoweringResult lower();

private:
    struct Binding {
        ValueId value = invalid_value;
        ValueId slot = invalid_value;
        Type type{TypeKind::Invalid};
    };

    using Env = std::map<std::string, Binding>;

    const ast::Program& program_;
    Module module_;
    std::vector<diagnostics::Diagnostic> diagnostics_;

    std::map<std::string, const ast::FunctionDecl*> functions_;
    std::map<std::string, const ast::GlobalDecl*> globals_;
    std::set<std::string> mutable_borrow_names_;

    FunctionId current_function_ = 0;
    BlockId current_block_ = invalid_block;
    const ast::FunctionDecl* current_declaration_ = nullptr;
    std::string global_initializer_name_;

    [[nodiscard]] Function& function();
    [[nodiscard]] const Function& function() const;
    [[nodiscard]] BasicBlock* block();
    [[nodiscard]] const BasicBlock* block() const;

    [[nodiscard]] ValueId create_value(Type type);
    void emit(Instruction instruction);
    void terminate(Terminator terminator);
    [[nodiscard]] BlockId start_block(std::string name);

    void lower_function(const ast::FunctionDecl& declaration);
    void lower_contract_checks(
        const ast::FunctionDecl& declaration,
        Env& env
    );
    void lower_global_initializer();
    void lower_block(const ast::Block& block, Env& env, bool create_scope);
    void lower_statement(const ast::Stmt& statement, Env& env);
    void lower_if(const ast::IfStmt& statement, Env& env);
    void lower_while(const ast::WhileStmt& statement, Env& env);
    [[nodiscard]] ValueId lower_match(const ast::MatchExpr& expression, Env& env,
                                      Type result_type, support::SourceSpan span);
    [[nodiscard]] ValueId lower_expression(const ast::Expr& expression, Env& env);
    [[nodiscard]] ValueId lower_logical(
        const ast::BinaryExpr& binary,
        Env& env,
        bool is_and
    );
    void collect_mutable_borrow_names(const ast::Block& block);
    void collect_mutable_borrow_names(const ast::Stmt& statement);
    void collect_mutable_borrow_names(const ast::Expr& expression);
    [[nodiscard]] ValueId read_binding(
        const Binding& binding,
        support::SourceSpan span
    );
    [[nodiscard]] ValueId materialize_binding(
        Binding& binding,
        support::SourceSpan span
    );
    [[nodiscard]] ValueId emit_load_local(
        ValueId slot,
        Type type,
        support::SourceSpan span
    );
    void emit_store_local(
        ValueId slot,
        ValueId value,
        support::SourceSpan span
    );

    [[nodiscard]] ValueId emit_constant(
        const ast::Expr& expression,
        const ast::LiteralValue& literal
    );
    [[nodiscard]] ValueId emit_bool_constant(
        bool value,
        support::SourceSpan span
    );
    [[nodiscard]] ValueId emit_binary(
        lexer::TokenType op,
        ValueId left,
        ValueId right,
        Type type,
        support::SourceSpan span
    );
    [[nodiscard]] ValueId emit_phi(
        Type type,
        std::vector<PhiIncoming> incoming,
        support::SourceSpan span
    );
    void emit_branch(BlockId target, support::SourceSpan span);
    void emit_conditional_branch(
        ValueId condition,
        BlockId true_target,
        BlockId false_target,
        support::SourceSpan span
    );
    void emit_return(ValueId value, support::SourceSpan span);
    void emit_contract_check(
        ValueId condition,
        std::string message,
        support::SourceSpan span
    );
    void lower_checked_return(
        ValueId value,
        Env& env,
        support::SourceSpan span
    );

    [[nodiscard]] std::string next_block_name(std::string_view prefix);
    [[nodiscard]] std::string unique_global_initializer_name() const;

    void error(
        std::string_view code,
        std::string_view message,
        support::SourceSpan span,
        std::string_view explanation
    );
};

} // namespace saofara::ir

#endif // SAOFARA_IR_LOWERER_HPP
