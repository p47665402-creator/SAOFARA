#include "saofara/ast/ast_printer.hpp"

#include "saofara/lexer/token.hpp"
#include "saofara/types/type.hpp"

#include <sstream>
#include <string_view>
#include <variant>

namespace saofara::ast {

namespace {

class Printer {
public:
    std::string print(const Program& program) {
        line("program");

        ++indent_;

        for (const auto& declaration : program.structs) {
            print_struct(declaration);
        }

        for (const auto& declaration : program.enums) {
            print_enum(declaration);
        }

        for (const auto& global : program.globals) {
            print_global(global);
        }

        for (const auto& function : program.functions) {
            print_function(function);
        }

        --indent_;

        return output_.str();
    }

private:
    void line(std::string_view text) {
        output_ << std::string(static_cast<std::size_t>(indent_ * 2), ' ')
                << text << '\n';
    }

    void print_struct(const StructDecl& declaration) {
        line("struct " + declaration.name);

        ++indent_;

        for (const auto& field : declaration.fields) {
            line("field " + field.name + ": " +
                 std::string(types::format_type(field.type)));
        }

        --indent_;
    }

    void print_enum(const EnumDecl& declaration) {
        line("enum " + declaration.name);

        ++indent_;

        for (const auto& variant : declaration.variants) {
            std::string text = "variant " + variant.name;

            if (!variant.payload_types.empty()) {
                text += "(";

                for (std::size_t index = 0;
                     index < variant.payload_types.size();
                     ++index) {
                    if (index != 0) {
                        text += ", ";
                    }

                    text += std::string(types::format_type(
                        variant.payload_types[index]
                    ));
                }

                text += ")";
            }

            line(text);
        }

        --indent_;
    }

    void print_global(const GlobalDecl& global) {
        line(std::string("global ") + (global.mutable_ ? "mut " : "") +
             global.name + ": " +
             std::string(types::format_type(global.type)));

        if (global.initializer) {
            ++indent_;
            print_expression(*global.initializer);
            --indent_;
        }
    }

    void print_function(const FunctionDecl& function) {
        std::string header = "fn " + function.name;
        if (!function.type_parameters.empty()) {
            header += "<";
            for (std::size_t index = 0;
                 index < function.type_parameters.size(); ++index) {
                if (index > 0) {
                    header += ", ";
                }
                header += function.type_parameters[index].name;
            }
            header += ">";
        }
        header += "(";

        for (std::size_t index = 0; index < function.parameters.size(); ++index) {
            if (index > 0) {
                header += ", ";
            }

            header += function.parameters[index].name + ": " +
                      std::string(types::format_type(
                          function.parameters[index].type
                      ));
        }

        header += ")";

        if (function.return_type.kind != types::TypeKind::Unit) {
            header += " -> " +
                      std::string(types::format_type(function.return_type));
        }

        line(header);

        ++indent_;

        for (const auto& contract : function.contracts) {
            line(std::string(contract.kind == ContractKind::Requires
                    ? "requires"
                    : "ensures"));

            if (contract.condition) {
                ++indent_;
                print_expression(*contract.condition);
                --indent_;
            }
        }

        if (function.body) {
            print_block(*function.body);
        }

        --indent_;
    }

    void print_block(const Block& block) {
        line("block");

        ++indent_;

        for (const auto& statement : block.statements) {
            print_statement(*statement);
        }

        --indent_;
    }

    void print_statement(const Stmt& statement) {
        if (const auto* declaration = std::get_if<LetStmt>(&statement.node)) {
            line(std::string("let ") + (declaration->mutable_ ? "mut " : "") +
                 declaration->name + ": " +
                 std::string(types::format_type(declaration->type)));

            ++indent_;

            if (declaration->initializer) {
                print_expression(*declaration->initializer);
            }

            --indent_;
            return;
        }

        if (const auto* assignment = std::get_if<AssignStmt>(&statement.node)) {
            line("assign " + assignment->name);
            ++indent_;

            if (assignment->value) {
                print_expression(*assignment->value);
            }

            --indent_;
            return;
        }

        if (const auto* return_statement = std::get_if<ReturnStmt>(
                &statement.node)) {
            line("return");
            ++indent_;

            if (return_statement->value) {
                print_expression(*return_statement->value);
            }

            --indent_;
            return;
        }

        if (const auto* if_statement = std::get_if<IfStmt>(&statement.node)) {
            line("if");
            ++indent_;

            if (if_statement->condition) {
                print_expression(*if_statement->condition);
            }

            if (if_statement->then_block) {
                print_block(*if_statement->then_block);
            }

            if (if_statement->else_block) {
                line("else");
                ++indent_;
                print_block(*if_statement->else_block);
                --indent_;
            }

            --indent_;
            return;
        }

        if (const auto* while_statement = std::get_if<WhileStmt>(
                &statement.node)) {
            line("while");
            ++indent_;

            if (while_statement->condition) {
                print_expression(*while_statement->condition);
            }

            if (while_statement->body) {
                print_block(*while_statement->body);
            }

            --indent_;
            return;
        }

        if (const auto* expression_statement = std::get_if<ExprStmt>(
                &statement.node)) {
            line("expression");
            ++indent_;

            if (expression_statement->expression) {
                print_expression(*expression_statement->expression);
            }

            --indent_;
            return;
        }

        if (const auto* block_statement = std::get_if<BlockStmt>(
                &statement.node)) {
            if (block_statement->block) {
                print_block(*block_statement->block);
            }
            return;
        }
    }

    void print_expression(const Expr& expression) {
        if (const auto* literal = std::get_if<IntegerLiteralExpr>(
                &expression.node)) {
            line("integer " + literal->lexeme);
            return;
        }

        if (const auto* literal = std::get_if<FloatLiteralExpr>(
                &expression.node)) {
            line("float " + literal->lexeme);
            return;
        }

        if (const auto* literal = std::get_if<StringLiteralExpr>(
                &expression.node)) {
            line("string " + literal->lexeme);
            return;
        }

        if (const auto* literal = std::get_if<BoolLiteralExpr>(
                &expression.node)) {
            line(literal->value ? "bool true" : "bool false");
            return;
        }

        if (const auto* identifier = std::get_if<IdentifierExpr>(
                &expression.node)) {
            line("identifier " + identifier->name);
            return;
        }

        if (const auto* borrow_expression = std::get_if<BorrowExpr>(
                &expression.node)) {
            line(std::string("borrow ") +
                 (borrow_expression->mutable_ ? "mut " : "") +
                 borrow_expression->name);
            return;
        }

        if (const auto* move_expression = std::get_if<MoveExpr>(
                &expression.node)) {
            line("move " + move_expression->name);
            return;
        }

        if (const auto* cast = std::get_if<CastExpr>(&expression.node)) {
            line("cast as " + std::string(types::format_type(cast->target_type)));
            ++indent_;
            if (cast->operand) {
                print_expression(*cast->operand);
            }
            --indent_;
            return;
        }

        if (const auto* unary = std::get_if<UnaryExpr>(&expression.node)) {
            line(std::string("unary ") +
                 std::string(lexer::token_type_name(unary->op)));
            ++indent_;

            if (unary->operand) {
                print_expression(*unary->operand);
            }

            --indent_;
            return;
        }

        if (const auto* binary = std::get_if<BinaryExpr>(&expression.node)) {
            line(std::string("binary ") +
                 std::string(lexer::token_type_name(binary->op)));
            ++indent_;

            if (binary->left) {
                print_expression(*binary->left);
            }

            if (binary->right) {
                print_expression(*binary->right);
            }

            --indent_;
            return;
        }

        if (const auto* call = std::get_if<CallExpr>(&expression.node)) {
            line("call " + call->callee);
            ++indent_;

            for (const auto& argument : call->arguments) {
                print_expression(*argument);
            }

            --indent_;
            return;
        }

        if (const auto* tuple = std::get_if<TupleLiteralExpr>(&expression.node)) {
            line("tuple");
            ++indent_;

            for (const auto& element : tuple->elements) {
                print_expression(*element);
            }

            --indent_;
            return;
        }

        if (const auto* access = std::get_if<TupleAccessExpr>(&expression.node)) {
            line("tuple-access " + std::to_string(access->index));
            ++indent_;

            if (access->base) {
                print_expression(*access->base);
            }

            --indent_;
            return;
        }

        if (const auto* array = std::get_if<ArrayLiteralExpr>(&expression.node)) {
            line("array");
            ++indent_;

            for (const auto& element : array->elements) {
                print_expression(*element);
            }

            --indent_;
            return;
        }

        if (const auto* access = std::get_if<ArrayAccessExpr>(&expression.node)) {
            line("array-access");
            ++indent_;

            if (access->base) {
                print_expression(*access->base);
            }

            if (access->index) {
                print_expression(*access->index);
            }

            --indent_;
            return;
        }

        if (const auto* literal = std::get_if<StructLiteralExpr>(
                &expression.node)) {
            line("struct-literal " + literal->name);
            ++indent_;

            for (const auto& field : literal->fields) {
                line("field " + field.name);

                if (field.value) {
                    ++indent_;
                    print_expression(*field.value);
                    --indent_;
                }
            }

            --indent_;
            return;
        }

        if (const auto* variant = std::get_if<EnumVariantExpr>(
                &expression.node)) {
            line("enum-variant " + variant->enum_name + "::" +
                 variant->variant);
            ++indent_;

            for (const auto& argument : variant->arguments) {
                print_expression(*argument);
            }

            --indent_;
            return;
        }

        if (const auto* access = std::get_if<FieldAccessExpr>(&expression.node)) {
            line("field-access " + access->field);
            ++indent_;

            if (access->base) {
                print_expression(*access->base);
            }

            --indent_;
            return;
        }

        if (const auto* match_expression = std::get_if<MatchExpr>(
                &expression.node)) {
            line("match-expr");
            ++indent_;

            if (match_expression->scrutinee) {
                print_expression(*match_expression->scrutinee);
            }

            for (const auto& arm : match_expression->arms) {
                line("arm");
                ++indent_;

                if (arm.pattern) {
                    print_pattern(*arm.pattern);
                }

                if (arm.body) {
                    print_expression(*arm.body);
                }

                --indent_;
            }

            --indent_;
            return;
        }
    }

    void print_pattern(const Pattern& pattern) {
        switch (pattern.kind) {
            case Pattern::Kind::Wildcard:
                line("pattern-wildcard");
                return;
            case Pattern::Kind::Binding:
                line("pattern-binding " + pattern.name);
                return;
            case Pattern::Kind::Variant:
                line("pattern-variant " + pattern.name + "::" +
                     pattern.variant);
                ++indent_;

                for (const auto& subpattern : pattern.subpatterns) {
                    if (subpattern) {
                        print_pattern(*subpattern);
                    }
                }

                --indent_;
                return;
        }
    }

private:
    std::ostringstream output_;
    int indent_ = 0;
};

} // namespace

std::string dump_program(const Program& program) {
    Printer printer;
    return printer.print(program);
}

} // namespace saofara::ast
