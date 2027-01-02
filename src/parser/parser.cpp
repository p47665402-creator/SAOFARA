#include "saofara/parser/parser.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

namespace saofara::parser {

namespace {

struct ParseError {
};

} // namespace

Parser::Parser(
    std::vector<lexer::Token> tokens,
    std::string source_name,
    support::ResourceLimits limits
)
    : tokens_(std::move(tokens)),
      source_name_(std::move(source_name)),
      limits_(limits) {
    if (tokens_.empty()) {
        tokens_.push_back(lexer::Token{});
        tokens_.back().type = lexer::TokenType::EndOfFile;
    }
}

const lexer::Token& Parser::current() const noexcept {
    return tokens_[current_];
}

const lexer::Token& Parser::previous() const noexcept {
    return current_ == 0 ? tokens_[0] : tokens_[current_ - 1];
}

const lexer::Token& Parser::peek(std::size_t distance) const noexcept {
    const std::size_t index = current_ + distance;

    if (index >= tokens_.size()) {
        return tokens_.back();
    }

    return tokens_[index];
}

bool Parser::check(lexer::TokenType type) const noexcept {
    return current().type == type;
}

bool Parser::is_at_end() const noexcept {
    return check(lexer::TokenType::EndOfFile);
}

const lexer::Token& Parser::advance() noexcept {
    if (!is_at_end()) {
        ++current_;
    }

    return previous();
}

bool Parser::match(lexer::TokenType type) noexcept {
    if (!check(type)) {
        return false;
    }

    advance();
    return true;
}

const lexer::Token& Parser::consume(
    lexer::TokenType type,
    std::string_view message,
    std::string_view explanation
) {
    if (check(type)) {
        return advance();
    }

    fail(
        diagnostics::parse_codes::expected_token,
        std::string(message) + ", found " + describe(current()),
        current().span,
        explanation
    );
}

std::string Parser::describe(const lexer::Token& token) const {
    if (token.type == lexer::TokenType::EndOfFile) {
        return "end of file";
    }

    if (!token.lexeme.empty()) {
        if (token.type == lexer::TokenType::Identifier ||
            token.type == lexer::TokenType::IntegerLiteral ||
            token.type == lexer::TokenType::FloatLiteral ||
            token.type == lexer::TokenType::StringLiteral) {
            return "'" + token.lexeme + "'";
        }

        return "'" + token.lexeme + "'";
    }

    return std::string(lexer::token_type_name(token.type));
}

[[noreturn]] void Parser::fail(
    std::string_view code,
    std::string_view message,
    support::SourceSpan span,
    std::string_view explanation
) {
    diagnostics_.push_back(diagnostics::make_diagnostic(
        code,
        diagnostics::Severity::Error,
        diagnostics::Phase::Parsing,
        message,
        source_name_,
        span,
        explanation
    ));

    throw ParseError{};
}

std::optional<ast::Program> Parser::parse() {
    ast::Program program;
    program.source_name = source_name_;

    while (!is_at_end()) {
        const std::size_t declaration_start = current_;

        try {
            parse_declaration(program);
        } catch (const ParseError&) {
            synchronize_declaration(declaration_start);
        }

        // Recovery must always make progress, even for malformed input that
        // fails without consuming the offending token.
        if (current_ == declaration_start && !is_at_end()) {
            advance();
        }
    }

    if (!diagnostics_.empty()) {
        return std::nullopt;
    }

    return program;
}

void Parser::synchronize_declaration(
    std::size_t declaration_start
) noexcept {
    std::size_t brace_depth = 0;
    const std::size_t consumed_end = std::min(current_, tokens_.size());

    // Reconstruct the nesting depth of the failed declaration. This lets
    // recovery skip malformed function bodies without mistaking local
    // declarations for top-level declarations.
    for (std::size_t index = declaration_start;
         index < consumed_end;
         ++index) {
        if (tokens_[index].type == lexer::TokenType::LeftBrace) {
            ++brace_depth;
        } else if (
            tokens_[index].type == lexer::TokenType::RightBrace &&
            brace_depth > 0
        ) {
            --brace_depth;
        }
    }

    while (!is_at_end()) {
        const lexer::TokenType type = current().type;

        // Function, struct and enum declarations are never valid inside a
        // function body. Treat them as safe synchronization points even if
        // the malformed declaration omitted a closing brace.
        if (type == lexer::TokenType::Fn ||
            type == lexer::TokenType::Struct ||
            type == lexer::TokenType::Enum) {
            return;
        }

        if (brace_depth == 0) {
            if (type == lexer::TokenType::Let) {
                return;
            }

            if (type == lexer::TokenType::RightBrace) {
                advance();
                return;
            }
        }

        if (type == lexer::TokenType::LeftBrace) {
            ++brace_depth;
        } else if (
            type == lexer::TokenType::RightBrace &&
            brace_depth > 0
        ) {
            --brace_depth;
        }

        advance();

        if (brace_depth == 0 &&
            previous().type == lexer::TokenType::RightBrace) {
            return;
        }

        if (brace_depth == 0 &&
            previous().type == lexer::TokenType::Semicolon) {
            return;
        }
    }
}

const std::vector<diagnostics::Diagnostic>& Parser::diagnostics() const noexcept {
    return diagnostics_;
}

void Parser::parse_declaration(ast::Program& program) {
    consume_node(current().span);

    if (match(lexer::TokenType::Fn)) {
        program.functions.push_back(parse_function());
        return;
    }

    if (match(lexer::TokenType::Struct)) {
        program.structs.push_back(parse_struct());
        return;
    }

    if (match(lexer::TokenType::Enum)) {
        program.enums.push_back(parse_enum());
        return;
    }

    if (match(lexer::TokenType::Let)) {
        const lexer::Token let_token = previous();
        const bool mutable_ = match(lexer::TokenType::Mut);
        const std::string name = parse_identifier("variable name");

        const lexer::Token& name_token = previous();

        consume(
            lexer::TokenType::Colon,
            "expected ':' after variable name",
            "Global variable declarations require an explicit type."
        );

        ast::Type type = parse_type();

        consume(
            lexer::TokenType::Equal,
            "expected '=' after variable type",
            "Every SAOFARA 0.1.0 variable must have an initializer."
        );

        ast::ExprPtr initializer = parse_expression();
        const lexer::Token& semicolon = consume(
            lexer::TokenType::Semicolon,
            "expected ';' after variable declaration",
            "Variable declarations end with a semicolon."
        );

        ast::GlobalDecl declaration;
        declaration.name = name;
        declaration.name_span = name_token.span;
        declaration.span = support::SourceSpan{
            let_token.span.start,
            semicolon.span.end
        };
        declaration.type = type;
        declaration.mutable_ = mutable_;
        declaration.initializer = std::move(initializer);

        program.globals.push_back(std::move(declaration));
        return;
    }

    fail(
        diagnostics::parse_codes::invalid_declaration,
        std::string("expected a function or variable declaration, found ") +
            describe(current()),
        current().span,
        "At the top level, SAOFARA 0.1.0 accepts struct and enum "
        "declarations, function declarations and variable declarations."
    );
}

ast::FunctionDecl Parser::parse_function() {
    const lexer::Token function_token = previous();
    const std::string name = parse_identifier("function name");
    const lexer::Token name_token = previous();

    std::vector<ast::TypeParameter> type_parameters;
    if (match(lexer::TokenType::Less)) {
        do {
            const std::string parameter_name =
                parse_identifier("generic type parameter");
            const lexer::Token parameter_token = previous();
            type_parameters.push_back(ast::TypeParameter{
                parameter_name, parameter_token.span
            });
        } while (match(lexer::TokenType::Comma));

        consume(
            lexer::TokenType::Greater,
            "expected '>' after generic type parameters",
            "Close the generic type parameter list with '>'."
        );
    }

    struct TypeParameterScope {
        std::vector<std::string>& active;
        std::size_t original_size;

        explicit TypeParameterScope(std::vector<std::string>& names)
            : active(names), original_size(names.size()) {}

        ~TypeParameterScope() {
            active.resize(original_size);
        }
    } type_parameter_scope(active_type_parameters_);

    for (const auto& parameter : type_parameters) {
        active_type_parameters_.push_back(parameter.name);
    }

    consume(
        lexer::TokenType::LeftParen,
        "expected '(' after function name",
        "A function declaration requires a parameter list."
    );

    std::vector<ast::Parameter> parameters;

    if (!check(lexer::TokenType::RightParen)) {
        do {
            const std::string parameter_name = parse_identifier("parameter name");
            const lexer::Token parameter_token = previous();

            consume(
                lexer::TokenType::Colon,
                "expected ':' after parameter name",
                "Every function parameter requires an explicit type."
            );

            ast::Parameter parameter;
            parameter.name = parameter_name;
            parameter.span = parameter_token.span;
            parameter.type = parse_type();

            parameters.push_back(std::move(parameter));
        } while (match(lexer::TokenType::Comma));
    }

    consume(
        lexer::TokenType::RightParen,
        "expected ')' after parameter list",
        "Close the function parameter list with ')'."
    );

    ast::Type return_type = types::make_type(types::TypeKind::Unit);
    bool has_explicit_return_type = false;

    if (match(lexer::TokenType::Arrow)) {
        return_type = parse_type();
        has_explicit_return_type = true;
    }

    std::vector<ast::ContractClause> contracts = parse_contracts();
    ast::Block body = parse_block();
    const support::SourceSpan body_span = body.span;

    ast::FunctionDecl function;
    function.name = name;
    function.name_span = name_token.span;
    function.type_parameters = std::move(type_parameters);
    function.span = support::SourceSpan{
        function_token.span.start,
        body_span.end
    };
    function.parameters = std::move(parameters);
    function.return_type = return_type;
    function.has_explicit_return_type = has_explicit_return_type;
    function.contracts = std::move(contracts);
    function.body = std::make_unique<ast::Block>(std::move(body));

    return function;
}

ast::StructDecl Parser::parse_struct() {
    const lexer::Token struct_token = previous();
    const std::string name = parse_identifier("struct name");
    const lexer::Token name_token = previous();

    consume(
        lexer::TokenType::LeftBrace,
        "expected '{' after struct name",
        "Struct declarations list named fields in braces."
    );

    ast::StructDecl declaration;
    declaration.name = name;
    declaration.name_span = name_token.span;

    if (check(lexer::TokenType::RightBrace)) {
        fail(
            diagnostics::parse_codes::invalid_declaration,
            "struct '" + name + "' must declare at least one field",
            current().span,
            "Zero-field structs are not supported in SAOFARA 0.1.0."
        );
    }

    while (true) {
        const std::string field_name = parse_identifier("field name");
        const lexer::Token field_token = previous();

        consume(
            lexer::TokenType::Colon,
            "expected ':' after field name",
            "Struct fields use the form 'name: Type'."
        );

        ast::StructFieldDecl field;
        field.name = field_name;
        field.name_span = field_token.span;
        field.type = parse_type();
        field.span = support::SourceSpan{
            field_token.span.start,
            field.type.span.end
        };
        declaration.fields.push_back(std::move(field));

        if (!match(lexer::TokenType::Comma)) {
            break;
        }

        if (check(lexer::TokenType::RightBrace)) {
            break;
        }
    }

    const lexer::Token& closing = consume(
        lexer::TokenType::RightBrace,
        "expected '}' after struct fields",
        "Close the struct declaration with '}'."
    );

    declaration.span = support::SourceSpan{
        struct_token.span.start,
        closing.span.end
    };
    return declaration;
}

ast::StructLiteralExpr Parser::parse_struct_literal(
    std::string name,
    support::SourceSpan name_span
) {
    (void)consume(
        lexer::TokenType::LeftBrace,
        "expected '{' after struct name",
        "Struct literals use 'Name { field: value, ... }'."
    );

    ast::StructLiteralExpr literal;
    literal.name = std::move(name);
    literal.name_span = name_span;

    while (true) {
        const std::string field_name = parse_identifier("field name");
        const lexer::Token field_token = previous();

        consume(
            lexer::TokenType::Colon,
            "expected ':' after field name",
            "Struct literal fields use the form 'name: value'."
        );

        ast::StructFieldInit field;
        field.name = field_name;
        field.name_span = field_token.span;
        field.value = parse_expression();
        field.span = support::SourceSpan{
            field_token.span.start,
            field.value->span.end
        };
        literal.fields.push_back(std::move(field));

        if (!match(lexer::TokenType::Comma)) {
            break;
        }

        if (check(lexer::TokenType::RightBrace)) {
            break;
        }
    }

    const lexer::Token& closing = consume(
        lexer::TokenType::RightBrace,
        "expected '}' after struct literal fields",
        "Close the struct literal with '}'."
    );

    literal.span = support::SourceSpan{
        name_span.start,
        closing.span.end
    };
    return literal;
}

ast::EnumDecl Parser::parse_enum() {
    const lexer::Token enum_token = previous();
    const std::string name = parse_identifier("enum name");
    const lexer::Token name_token = previous();

    consume(
        lexer::TokenType::LeftBrace,
        "expected '{' after enum name",
        "Enum declarations list variants in braces."
    );

    ast::EnumDecl declaration;
    declaration.name = name;
    declaration.name_span = name_token.span;

    if (check(lexer::TokenType::RightBrace)) {
        fail(
            diagnostics::parse_codes::invalid_declaration,
            "enum '" + name + "' must declare at least one variant",
            current().span,
            "Zero-variant enums are not supported in SAOFARA 0.1.0."
        );
    }

    while (true) {
        const std::string variant_name = parse_identifier("variant name");
        const lexer::Token variant_token = previous();

        ast::EnumVariantDecl variant;
        variant.name = variant_name;
        variant.name_span = variant_token.span;
        variant.span = variant_token.span;

        if (match(lexer::TokenType::LeftParen)) {
            if (!check(lexer::TokenType::RightParen)) {
                do {
                    variant.payload_types.push_back(parse_type());
                } while (match(lexer::TokenType::Comma));
            }

            const lexer::Token& closing = consume(
                lexer::TokenType::RightParen,
                "expected ')' after variant payload types",
                "Variant payloads list comma-separated types, such as "
                "'Rect(i32, i32)'."
            );

            variant.span = support::SourceSpan{
                variant_token.span.start,
                closing.span.end
            };
        }

        declaration.variants.push_back(std::move(variant));

        if (!match(lexer::TokenType::Comma)) {
            break;
        }

        if (check(lexer::TokenType::RightBrace)) {
            break;
        }
    }

    const lexer::Token& closing = consume(
        lexer::TokenType::RightBrace,
        "expected '}' after enum variants",
        "Close the enum declaration with '}'."
    );

    declaration.span = support::SourceSpan{
        enum_token.span.start,
        closing.span.end
    };
    return declaration;
}

ast::EnumVariantExpr Parser::parse_enum_variant(
    std::string enum_name,
    support::SourceSpan enum_span
) {
    (void)consume(
        lexer::TokenType::ColonColon,
        "expected '::' after enum name",
        "Enum variants are constructed with 'EnumName::Variant'."
    );

    ast::EnumVariantExpr variant;
    variant.enum_name = std::move(enum_name);
    variant.enum_span = enum_span;
    variant.variant = parse_identifier("variant name");

    const lexer::Token variant_token = previous();
    variant.variant_span = variant_token.span;
    variant.span = support::SourceSpan{
        enum_span.start,
        variant_token.span.end
    };

    if (match(lexer::TokenType::LeftParen)) {
        if (!check(lexer::TokenType::RightParen)) {
            do {
                variant.arguments.push_back(parse_expression());
            } while (match(lexer::TokenType::Comma));
        }

        const lexer::Token& closing = consume(
            lexer::TokenType::RightParen,
            "expected ')' after variant arguments",
            "Close the variant argument list with ')'."
        );

        variant.span = support::SourceSpan{
            enum_span.start,
            closing.span.end
        };
    }

    return variant;
}

std::vector<ast::ContractClause> Parser::parse_contracts() {
    std::vector<ast::ContractClause> contracts;

    while (check(lexer::TokenType::Requires) ||
           check(lexer::TokenType::Ensures)) {
        const lexer::Token keyword = advance();

        ast::ContractClause clause;
        clause.kind = keyword.type == lexer::TokenType::Requires
            ? ast::ContractKind::Requires
            : ast::ContractKind::Ensures;
        clause.condition = parse_expression();

        const lexer::Token& semicolon = consume(
            lexer::TokenType::Semicolon,
            "expected ';' after contract clause",
            "Function contracts end with a semicolon."
        );
        clause.span = support::SourceSpan{
            keyword.span.start,
            semicolon.span.end
        };

        contracts.push_back(std::move(clause));
    }

    return contracts;
}

ast::Block Parser::parse_block() {
    DepthGuard guard(*this, current().span);
    consume_node(current().span);

    const lexer::Token& opening = consume(
        lexer::TokenType::LeftBrace,
        "expected '{' to start a block",
        "SAOFARA 0.1.0 requires braces around function and control-flow "
        "blocks."
    );

    ast::Block block;
    block.span.start = opening.span.start;

    while (!check(lexer::TokenType::RightBrace)) {
        if (is_at_end()) {
            fail(
                diagnostics::parse_codes::expected_token,
                "expected '}' to close the block, found end of file",
                current().span,
                "Every opening brace must have a matching closing brace."
            );
        }

        block.statements.push_back(parse_statement());
    }

    const lexer::Token& closing = advance();
    block.span.end = closing.span.end;

    return block;
}

ast::StmtPtr Parser::parse_statement() {
    DepthGuard guard(*this, current().span);

    if (match(lexer::TokenType::Let)) {
        return parse_let_statement();
    }

    if (match(lexer::TokenType::Return)) {
        return parse_return_statement();
    }

    if (match(lexer::TokenType::If)) {
        return parse_if_statement();
    }

    if (match(lexer::TokenType::While)) {
        return parse_while_statement();
    }

    if (check(lexer::TokenType::LeftBrace)) {
        ast::Block block = parse_block();

        ast::BlockStmt statement;
        statement.block = std::make_unique<ast::Block>(std::move(block));

        ast::Stmt result;
        result.span = statement.block->span;
        result.node = std::move(statement);

        return make_stmt(std::move(result));
    }

    if (check(lexer::TokenType::Identifier) &&
        peek(1).type == lexer::TokenType::Equal) {
        return parse_assignment_statement();
    }

    ast::ExprPtr expression = parse_expression();
    const lexer::Token& semicolon = consume(
        lexer::TokenType::Semicolon,
        "expected ';' after expression",
        "Expression statements end with a semicolon."
    );

    ast::ExprStmt statement;
    statement.expression = std::move(expression);

    ast::Stmt result;
    result.span = support::SourceSpan{
        statement.expression->span.start,
        semicolon.span.end
    };
    result.node = std::move(statement);

    return make_stmt(std::move(result));
}

ast::StmtPtr Parser::parse_let_statement() {
    const lexer::Token let_token = previous();
    const bool mutable_ = match(lexer::TokenType::Mut);
    const std::string name = parse_identifier("variable name");
    const lexer::Token name_token = previous();

    ast::Type type{saofara::types::TypeKind::Invalid};

    if (match(lexer::TokenType::Colon)) {
        type = parse_type();
    }

    consume(
        lexer::TokenType::Equal,
        "expected '=' after variable name or type annotation",
        "Local variables may omit the type annotation; the initializer is then used for local type inference."
    );

    ast::ExprPtr initializer = parse_expression();
    const lexer::Token& semicolon = consume(
        lexer::TokenType::Semicolon,
        "expected ';' after variable declaration",
        "Variable declarations end with a semicolon."
    );

    ast::LetStmt statement;
    statement.name = name;
    statement.name_span = name_token.span;
    statement.type = type;
    statement.mutable_ = mutable_;
    statement.initializer = std::move(initializer);

    ast::Stmt result;
    result.span = support::SourceSpan{let_token.span.start, semicolon.span.end};
    result.node = std::move(statement);

    return make_stmt(std::move(result));
}

ast::StmtPtr Parser::parse_assignment_statement() {
    const lexer::Token name_token = advance();
    const std::string name = name_token.lexeme;

    consume(
        lexer::TokenType::Equal,
        "expected '=' in assignment",
        "Assignments use the form 'name = expression;'."
    );

    ast::ExprPtr value = parse_expression();
    const lexer::Token& semicolon = consume(
        lexer::TokenType::Semicolon,
        "expected ';' after assignment",
        "Assignments end with a semicolon."
    );

    ast::AssignStmt statement;
    statement.name = name;
    statement.name_span = name_token.span;
    statement.value = std::move(value);

    ast::Stmt result;
    result.span = support::SourceSpan{
        name_token.span.start,
        semicolon.span.end
    };
    result.node = std::move(statement);

    return make_stmt(std::move(result));
}

ast::StmtPtr Parser::parse_return_statement() {
    const lexer::Token return_token = previous();
    ast::ExprPtr value;

    if (match(lexer::TokenType::Semicolon)) {
        const lexer::Token& semicolon = previous();

        ast::ReturnStmt statement;
        statement.keyword_span = return_token.span;

        ast::Stmt result;
        result.span = support::SourceSpan{
            return_token.span.start,
            semicolon.span.end
        };
        result.node = std::move(statement);

        return make_stmt(std::move(result));
    }

    value = parse_expression();
    const lexer::Token& semicolon = consume(
        lexer::TokenType::Semicolon,
        "expected ';' after return value",
        "Return statements end with a semicolon."
    );

    ast::ReturnStmt statement;
    statement.keyword_span = return_token.span;
    statement.value = std::move(value);

    ast::Stmt result;
    result.span = support::SourceSpan{
        return_token.span.start,
        semicolon.span.end
    };
    result.node = std::move(statement);

    return make_stmt(std::move(result));
}

ast::StmtPtr Parser::parse_if_statement() {
    const lexer::Token if_token = previous();
    ast::ExprPtr condition = parse_expression();
    ast::Block then_block = parse_block();
    std::unique_ptr<ast::Block> else_block;

    if (match(lexer::TokenType::Else)) {
        if (check(lexer::TokenType::If)) {
            // Represent "else if" as a nested IfStmt in the else block.
            // Re-enter parse_statement so the normal statement-depth limit
            // applies to every link in a potentially hostile else-if chain.
            else_block = std::make_unique<ast::Block>();
            ast::StmtPtr nested = parse_statement();
            else_block->span = nested->span;
            else_block->statements.push_back(std::move(nested));
        } else {
            else_block = std::make_unique<ast::Block>(parse_block());
        }
    }

    ast::IfStmt statement;
    statement.condition = std::move(condition);
    statement.then_block =
        std::make_unique<ast::Block>(std::move(then_block));
    statement.else_block = std::move(else_block);

    ast::Stmt result;
    result.span.start = if_token.span.start;
    result.span.end = statement.else_block
                          ? statement.else_block->span.end
                          : statement.then_block->span.end;
    result.node = std::move(statement);

    return make_stmt(std::move(result));
}

ast::StmtPtr Parser::parse_while_statement() {
    const lexer::Token while_token = previous();
    ast::ExprPtr condition = parse_expression();
    ast::Block body = parse_block();

    ast::WhileStmt statement;
    statement.condition = std::move(condition);
    statement.body = std::make_unique<ast::Block>(std::move(body));

    ast::Stmt result;
    result.span = support::SourceSpan{
        while_token.span.start,
        statement.body->span.end
    };
    result.node = std::move(statement);

    return make_stmt(std::move(result));
}

ast::ExprPtr Parser::parse_expression() {
    DepthGuard guard(*this, current().span);
    return parse_logical_or();
}

ast::ExprPtr Parser::parse_logical_or() {
    ast::ExprPtr expression = parse_logical_and();

    while (match(lexer::TokenType::OrOr)) {
        const lexer::Token& op = previous();
        ast::ExprPtr right = parse_logical_and();

        const support::SourceSpan span{expression->span.start, right->span.end};
        ast::BinaryExpr binary;
        binary.op = op.type;
        binary.left = std::move(expression);
        binary.right = std::move(right);

        expression = make_expr(
            ast::Expr{span, std::move(binary)}
        );
    }

    return expression;
}

ast::ExprPtr Parser::parse_logical_and() {
    ast::ExprPtr expression = parse_equality();

    while (match(lexer::TokenType::AndAnd)) {
        const lexer::Token& op = previous();
        ast::ExprPtr right = parse_equality();

        const support::SourceSpan span{expression->span.start, right->span.end};
        ast::BinaryExpr binary;
        binary.op = op.type;
        binary.left = std::move(expression);
        binary.right = std::move(right);

        expression = make_expr(
            ast::Expr{span, std::move(binary)}
        );
    }

    return expression;
}

ast::ExprPtr Parser::parse_equality() {
    ast::ExprPtr expression = parse_comparison();

    while (check(lexer::TokenType::EqualEqual) ||
           check(lexer::TokenType::BangEqual)) {
        const lexer::Token op = advance();
        ast::ExprPtr right = parse_comparison();

        const support::SourceSpan span{expression->span.start, right->span.end};
        ast::BinaryExpr binary;
        binary.op = op.type;
        binary.left = std::move(expression);
        binary.right = std::move(right);

        expression = make_expr(
            ast::Expr{span, std::move(binary)}
        );
    }

    return expression;
}

ast::ExprPtr Parser::parse_comparison() {
    ast::ExprPtr expression = parse_additive();

    while (check(lexer::TokenType::Less) ||
           check(lexer::TokenType::LessEqual) ||
           check(lexer::TokenType::Greater) ||
           check(lexer::TokenType::GreaterEqual)) {
        const lexer::Token op = advance();
        ast::ExprPtr right = parse_additive();

        const support::SourceSpan span{expression->span.start, right->span.end};
        ast::BinaryExpr binary;
        binary.op = op.type;
        binary.left = std::move(expression);
        binary.right = std::move(right);

        expression = make_expr(
            ast::Expr{span, std::move(binary)}
        );
    }

    return expression;
}

ast::ExprPtr Parser::parse_additive() {
    ast::ExprPtr expression = parse_multiplicative();

    while (check(lexer::TokenType::Plus) ||
           check(lexer::TokenType::Minus)) {
        const lexer::Token op = advance();
        ast::ExprPtr right = parse_multiplicative();

        const support::SourceSpan span{expression->span.start, right->span.end};
        ast::BinaryExpr binary;
        binary.op = op.type;
        binary.left = std::move(expression);
        binary.right = std::move(right);

        expression = make_expr(
            ast::Expr{span, std::move(binary)}
        );
    }

    return expression;
}

ast::ExprPtr Parser::parse_multiplicative() {
    ast::ExprPtr expression = parse_unary();

    while (check(lexer::TokenType::Star) ||
           check(lexer::TokenType::Slash) ||
           check(lexer::TokenType::Percent)) {
        const lexer::Token op = advance();
        ast::ExprPtr right = parse_unary();

        const support::SourceSpan span{expression->span.start, right->span.end};
        ast::BinaryExpr binary;
        binary.op = op.type;
        binary.left = std::move(expression);
        binary.right = std::move(right);

        expression = make_expr(
            ast::Expr{span, std::move(binary)}
        );
    }

    return expression;
}

ast::ExprPtr Parser::parse_unary() {
    if (match(lexer::TokenType::Amp)) {
        const lexer::Token keyword = previous();
        const bool mutable_borrow = match(lexer::TokenType::Mut);
        const lexer::Token& name = consume(
            lexer::TokenType::Identifier,
            "expected variable name after '&'",
            "Borrowing has the form '&name' or '&mut name'."
        );

        ast::BorrowExpr borrow_expression;
        borrow_expression.name = name.lexeme;
        borrow_expression.name_span = name.span;
        borrow_expression.mutable_ = mutable_borrow;

        return make_expr(
            ast::Expr{
                support::SourceSpan{keyword.span.start, name.span.end},
                std::move(borrow_expression)
            }
        );
    }

    if (match(lexer::TokenType::Move)) {
        const lexer::Token keyword = previous();
        const lexer::Token& name = consume(
            lexer::TokenType::Identifier,
            "expected variable name after 'move'",
            "Explicit ownership transfer has the form 'move name'."
        );

        ast::MoveExpr move_expression;
        move_expression.name = name.lexeme;
        move_expression.name_span = name.span;

        return make_expr(
            ast::Expr{
                support::SourceSpan{keyword.span.start, name.span.end},
                std::move(move_expression)
            }
        );
    }

    if (check(lexer::TokenType::Bang) || check(lexer::TokenType::Minus)) {
        const lexer::Token op = advance();
        ast::ExprPtr operand = parse_primary();

        const support::SourceSpan span{op.span.start, operand->span.end};
        ast::UnaryExpr unary;
        unary.op = op.type;
        unary.operand = std::move(operand);

        return make_expr(
            ast::Expr{span, std::move(unary)}
        );
    }

    return parse_primary();
}

ast::ExprPtr Parser::parse_primary() {
    ast::ExprPtr expression = parse_atom();

    while (true) {
        if (match(lexer::TokenType::As)) {
            const lexer::Token as_token = previous();
            ast::Type target_type = parse_type();
            ast::CastExpr cast;
            cast.operand = std::move(expression);
            cast.target_type = std::move(target_type);
            cast.as_span = as_token.span;
            const support::SourceSpan base_span = cast.operand->span;
            const support::SourceSpan target_span = previous().span;
            expression = make_expr(
                ast::Expr{
                    support::SourceSpan{base_span.start, target_span.end},
                    std::move(cast)
                }
            );
            continue;
        }

        if (match(lexer::TokenType::Dot)) {
            if (check(lexer::TokenType::Identifier)) {
                const lexer::Token field = advance();
                ast::FieldAccessExpr access;
                access.base = std::move(expression);
                access.field = field.lexeme;
                access.field_span = field.span;
                const support::SourceSpan base_span = access.base->span;

                expression = make_expr(
                    ast::Expr{
                        support::SourceSpan{base_span.start, field.span.end},
                        std::move(access)
                    }
                );
                continue;
            }

            if (!check(lexer::TokenType::IntegerLiteral) &&
                !check(lexer::TokenType::FloatLiteral)) {
                fail(
                    diagnostics::parse_codes::expected_token,
                    "expected a field name or tuple index after '.', found " +
                        describe(current()),
                    current().span,
                    "Struct fields use names such as '.x'; tuple fields use "
                    "zero-based decimal indices such as '.0'."
                );
            }

            const lexer::Token field = advance();
            std::vector<std::pair<std::size_t, support::SourceSpan>> indices;

            if (field.type == lexer::TokenType::IntegerLiteral) {
                indices.emplace_back(
                    parse_size_literal(
                        field.lexeme,
                        field.span,
                        "tuple field index"
                    ),
                    field.span
                );
            } else {
                const std::size_t dot = field.lexeme.find('.');

                if (dot == std::string::npos) {
                    fail(
                        diagnostics::parse_codes::unexpected_token,
                        "invalid tuple field index '" + field.lexeme + "'",
                        field.span,
                        "Tuple fields use zero-based decimal indices such as '.0' or '.1'."
                    );
                }

                const std::string_view left(field.lexeme.data(), dot);
                const std::string_view right(
                    field.lexeme.data() + dot + 1,
                    field.lexeme.size() - dot - 1
                );
                const support::SourcePosition left_end{
                    field.span.start.offset + dot,
                    field.span.start.line,
                    field.span.start.column + dot
                };
                const support::SourcePosition right_start{
                    left_end.offset + 1,
                    left_end.line,
                    left_end.column + 1
                };
                const support::SourceSpan left_span{
                    field.span.start,
                    left_end
                };
                const support::SourceSpan right_span{
                    right_start,
                    field.span.end
                };
                indices.emplace_back(
                    parse_size_literal(
                        left,
                        left_span,
                        "tuple field index"
                    ),
                    left_span
                );
                indices.emplace_back(
                    parse_size_literal(
                        right,
                        right_span,
                        "tuple field index"
                    ),
                    right_span
                );
            }

            for (const auto& [index, index_span] : indices) {
                ast::TupleAccessExpr access;
                access.base = std::move(expression);
                access.index = index;
                access.index_span = index_span;
                const support::SourceSpan base_span = access.base->span;

                expression = make_expr(
                    ast::Expr{
                        support::SourceSpan{base_span.start, index_span.end},
                        std::move(access)
                    }
                );
            }

            continue;
        }

        if (!match(lexer::TokenType::LeftBracket)) {
            break;
        }

        const lexer::Token opening = previous();
        ast::ArrayAccessExpr access;
        access.base = std::move(expression);
        access.index = parse_expression();
        const lexer::Token& closing = consume(
            lexer::TokenType::RightBracket,
            "expected ']' after array index",
            "Array indexing uses the form 'values[index]'."
        );
        access.bracket_span = support::SourceSpan{
            opening.span.start,
            closing.span.end
        };
        const support::SourceSpan base_span = access.base->span;

        expression = make_expr(
            ast::Expr{
                support::SourceSpan{base_span.start, closing.span.end},
                std::move(access)
            }
        );
    }

    return expression;
}

ast::ExprPtr Parser::parse_atom() {
    if (match(lexer::TokenType::Match)) {
        ast::MatchExpr match_expression = parse_match();
        const support::SourceSpan span = match_expression.span;

        return make_expr(
            ast::Expr{span, std::move(match_expression)}
        );
    }

    if (match(lexer::TokenType::IntegerLiteral)) {
        const lexer::Token token = previous();

        ast::IntegerLiteralExpr literal;
        literal.lexeme = token.lexeme;

        return make_expr(
            ast::Expr{token.span, std::move(literal)}
        );
    }

    if (match(lexer::TokenType::FloatLiteral)) {
        const lexer::Token token = previous();

        ast::FloatLiteralExpr literal;
        literal.lexeme = token.lexeme;

        return make_expr(
            ast::Expr{token.span, std::move(literal)}
        );
    }

    if (match(lexer::TokenType::StringLiteral)) {
        const lexer::Token token = previous();

        ast::StringLiteralExpr literal;
        literal.lexeme = token.lexeme;

        return make_expr(
            ast::Expr{token.span, std::move(literal)}
        );
    }

    if (match(lexer::TokenType::True) ||
        match(lexer::TokenType::False) ||
        match(lexer::TokenType::BooleanLiteral)) {
        const lexer::Token token = previous();

        ast::BoolLiteralExpr literal;
        literal.value = token.lexeme == "true";

        return make_expr(
            ast::Expr{token.span, std::move(literal)}
        );
    }

    if (match(lexer::TokenType::Identifier)) {
        const lexer::Token name = previous();

        if (check(lexer::TokenType::LeftBrace) &&
            peek(1).type == lexer::TokenType::Identifier &&
            peek(2).type == lexer::TokenType::Colon) {
            ast::StructLiteralExpr literal = parse_struct_literal(
                name.lexeme,
                name.span
            );
            const support::SourceSpan span = literal.span;

            return make_expr(
                ast::Expr{span, std::move(literal)}
            );
        }

        if (check(lexer::TokenType::ColonColon)) {
            ast::EnumVariantExpr variant = parse_enum_variant(
                name.lexeme,
                name.span
            );
            const support::SourceSpan span = variant.span;

            return make_expr(
                ast::Expr{span, std::move(variant)}
            );
        }

        if (match(lexer::TokenType::LeftParen)) {
            std::vector<ast::ExprPtr> arguments;

            if (!check(lexer::TokenType::RightParen)) {
                do {
                    arguments.push_back(parse_expression());
                } while (match(lexer::TokenType::Comma));
            }

            const lexer::Token& closing = consume(
                lexer::TokenType::RightParen,
                "expected ')' after function arguments",
                "Close the argument list with ')'."
            );

            ast::CallExpr call;
            call.callee = name.lexeme;
            call.callee_span = name.span;
            call.arguments = std::move(arguments);

            return make_expr(
                ast::Expr{
                    support::SourceSpan{name.span.start, closing.span.end},
                    std::move(call)
                }
            );
        }

        ast::IdentifierExpr identifier;
        identifier.name = name.lexeme;

        return make_expr(
            ast::Expr{name.span, std::move(identifier)}
        );
    }

    if (match(lexer::TokenType::LeftBracket)) {
        const lexer::Token opening = previous();

        if (check(lexer::TokenType::RightBracket)) {
            fail(
                diagnostics::parse_codes::expected_expression,
                "expected an array element",
                current().span,
                "Array literals list one or more comma-separated elements."
            );
        }

        ast::ArrayLiteralExpr array;
        array.elements.push_back(parse_expression());

        while (match(lexer::TokenType::Comma)) {
            if (check(lexer::TokenType::RightBracket)) {
                fail(
                    diagnostics::parse_codes::expected_expression,
                    "expected an array element after ','",
                    current().span,
                    "Array literals list one or more comma-separated elements."
                );
            }

            array.elements.push_back(parse_expression());
        }

        const lexer::Token& closing = consume(
            lexer::TokenType::RightBracket,
            "expected ']' after array elements",
            "Close the array literal with ']'."
        );

        return make_expr(
            ast::Expr{
                support::SourceSpan{opening.span.start, closing.span.end},
                std::move(array)
            }
        );
    }

    if (match(lexer::TokenType::LeftParen)) {
        const lexer::Token opening = previous();

        if (check(lexer::TokenType::RightParen)) {
            fail(
                diagnostics::parse_codes::expected_expression,
                "expected an expression in parentheses",
                current().span,
                "Empty parentheses are not valid SAOFARA expressions."
            );
        }

        ast::ExprPtr expression = parse_expression();

        if (!match(lexer::TokenType::Comma)) {
            consume(
                lexer::TokenType::RightParen,
                "expected ')' after expression",
                "Close the parenthesized expression with ')'."
            );

            return expression;
        }

        ast::TupleLiteralExpr tuple;
        tuple.elements.push_back(std::move(expression));

        do {
            if (check(lexer::TokenType::RightParen)) {
                fail(
                    diagnostics::parse_codes::expected_expression,
                    "expected a tuple element after ','",
                    current().span,
                    "Tuple literals list at least two comma-separated elements."
                );
            }

            tuple.elements.push_back(parse_expression());
        } while (match(lexer::TokenType::Comma));

        const lexer::Token& closing = consume(
            lexer::TokenType::RightParen,
            "expected ')' after tuple elements",
            "Close the tuple literal with ')'."
        );

        return make_expr(
            ast::Expr{
                support::SourceSpan{opening.span.start, closing.span.end},
                std::move(tuple)
            }
        );
    }

    fail(
        diagnostics::parse_codes::expected_expression,
        std::string("expected an expression, found ") + describe(current()),
        current().span,
        "Expressions are literals, identifiers, function calls, unary "
        "operations, binary operations or parenthesized expressions."
    );
}

ast::MatchExpr Parser::parse_match() {
    DepthGuard guard(*this, previous().span);
    const lexer::Token match_token = previous();

    ast::MatchExpr match_expression;
    match_expression.match_span = match_token.span;

    if (check(lexer::TokenType::LeftBrace)) {
        fail(
            diagnostics::parse_codes::expected_expression,
            "expected an expression after 'match', found '{'",
            current().span,
            "Match expressions inspect a value: 'match value { pattern => expression }'."
        );
    }

    match_expression.scrutinee = parse_expression();

    consume(
        lexer::TokenType::LeftBrace,
        "expected '{' after the matched expression",
        "Match expressions list arms in braces: "
        "'match value { pattern => expression, ... }'."
    );

    if (check(lexer::TokenType::RightBrace)) {
        fail(
            diagnostics::parse_codes::invalid_declaration,
            "match expression must declare at least one arm",
            current().span,
            "Add at least one 'pattern => expression' arm."
        );
    }

    while (true) {
        ast::MatchArm arm;
        arm.pattern = parse_pattern();

        const lexer::Token arrow = consume(
            lexer::TokenType::FatArrow,
            "expected '=>' after a match pattern",
            "Match arms use the form 'pattern => expression'."
        );
        arm.arrow_span = arrow.span;
        arm.body = parse_expression();
        arm.span = support::SourceSpan{
            arm.pattern->span.start,
            arm.body->span.end
        };
        match_expression.arms.push_back(std::move(arm));

        if (!match(lexer::TokenType::Comma)) {
            break;
        }

        if (check(lexer::TokenType::RightBrace)) {
            break;
        }
    }

    const lexer::Token& closing = consume(
        lexer::TokenType::RightBrace,
        "expected '}' after match arms",
        "Close the match expression with '}'."
    );

    match_expression.span = support::SourceSpan{
        match_token.span.start,
        closing.span.end
    };
    return match_expression;
}

ast::PatternPtr Parser::parse_pattern() {
    DepthGuard guard(*this, current().span);
    consume_node(current().span);

    if (!check(lexer::TokenType::Identifier)) {
        fail(
            diagnostics::parse_codes::expected_token,
            "expected a pattern, found " + describe(current()),
            current().span,
            "Patterns are '_', a binding name, or an enum variant such as "
            "'Shape::Circle(r)'."
        );
    }

    const lexer::Token name = advance();
    auto pattern = std::make_unique<ast::Pattern>();
    pattern->span = name.span;
    pattern->name_span = name.span;

    if (name.lexeme == "_") {
        if (check(lexer::TokenType::ColonColon)) {
            fail(
                diagnostics::parse_codes::unexpected_token,
                "'_' cannot be used as an enum name in a pattern",
                name.span,
                "Use '_' alone as a wildcard pattern, or name an enum such as "
                "'Shape::Circle(r)'."
            );
        }

        pattern->kind = ast::Pattern::Kind::Wildcard;
        return pattern;
    }

    if (match(lexer::TokenType::ColonColon)) {
        pattern->kind = ast::Pattern::Kind::Variant;
        pattern->name = name.lexeme;
        pattern->name_span = name.span;
        pattern->variant = parse_identifier("variant name");

        const lexer::Token variant_token = previous();
        pattern->variant_span = variant_token.span;
        pattern->span = support::SourceSpan{
            name.span.start,
            variant_token.span.end
        };

        if (match(lexer::TokenType::LeftParen)) {
            if (!check(lexer::TokenType::RightParen)) {
                do {
                    pattern->subpatterns.push_back(parse_pattern());
                } while (match(lexer::TokenType::Comma));
            }

            const lexer::Token& closing = consume(
                lexer::TokenType::RightParen,
                "expected ')' after variant pattern arguments",
                "Variant patterns list one pattern per payload, such as "
                "'Shape::Rect(w, h)'."
            );

            pattern->span = support::SourceSpan{
                name.span.start,
                closing.span.end
            };
        }

        return pattern;
    }

    pattern->kind = ast::Pattern::Kind::Binding;
    pattern->name = name.lexeme;
    return pattern;
}

std::size_t Parser::parse_size_literal(
    std::string_view text,
    support::SourceSpan span,
    std::string_view role
) {
    std::string digits(text);
    digits.erase(
        std::remove(digits.begin(), digits.end(), '_'),
        digits.end()
    );

    std::uint64_t value = 0;
    const auto parsed = std::from_chars(
        digits.data(),
        digits.data() + digits.size(),
        value
    );

    if (digits.empty() || parsed.ec != std::errc{} ||
        parsed.ptr != digits.data() + digits.size() ||
        value > std::numeric_limits<std::size_t>::max()) {
        fail(
            diagnostics::parse_codes::unexpected_token,
            "invalid " + std::string(role) + " '" + std::string(text) + "'",
            span,
            "Use a non-negative decimal integer."
        );
    }

    return static_cast<std::size_t>(value);
}

ast::Type Parser::parse_type() {
    DepthGuard guard(*this, current().span);
    consume_node(current().span);

    if (match(lexer::TokenType::LeftBracket)) {
        const lexer::Token opening = previous();
        ast::Type element = parse_type();

        consume(
            lexer::TokenType::Semicolon,
            "expected ';' in an array type",
            "Array types use the form '[T; N]' with a positive length."
        );

        if (!check(lexer::TokenType::IntegerLiteral)) {
            fail(
                diagnostics::parse_codes::expected_type,
                "expected an array length, found " + describe(current()),
                current().span,
                "Array types use the form '[T; N]' with a positive length."
            );
        }

        const lexer::Token length = advance();
        const std::size_t count = parse_size_literal(
            length.lexeme,
            length.span,
            "array length"
        );

        if (count == 0) {
            fail(
                diagnostics::parse_codes::expected_type,
                "array length must be positive",
                length.span,
                "Zero-length arrays are not supported in SAOFARA 0.1.0."
            );
        }

        if (count > 1048576) {
            fail(
                diagnostics::parse_codes::expected_type,
                "array length is too large",
                length.span,
                "Array lengths must not exceed 1048576 elements."
            );
        }

        const lexer::Token& closing = consume(
            lexer::TokenType::RightBracket,
            "expected ']' after the array length",
            "Array types use the form '[T; N]' with a positive length."
        );

        ast::Type array;
        array.kind = types::TypeKind::Array;
        array.elements.push_back(std::move(element));
        array.array_length = count;
        array.span = support::SourceSpan{opening.span.start, closing.span.end};
        return array;
    }

    if (match(lexer::TokenType::LeftParen)) {
        const lexer::Token opening = previous();

        if (check(lexer::TokenType::RightParen)) {
            fail(
                diagnostics::parse_codes::expected_type,
                "expected a tuple element type",
                current().span,
                "Tuple types list at least two comma-separated element types."
            );
        }

        ast::Type first = parse_type();

        if (!match(lexer::TokenType::Comma)) {
            fail(
                diagnostics::parse_codes::expected_type,
                "expected ',' in a tuple type",
                current().span,
                "Tuple types list at least two comma-separated element types."
            );
        }

        ast::Type tuple;
        tuple.kind = types::TypeKind::Tuple;
        tuple.elements.push_back(std::move(first));

        do {
            if (check(lexer::TokenType::RightParen)) {
                fail(
                    diagnostics::parse_codes::expected_type,
                    "expected a tuple element type after ','",
                    current().span,
                    "Tuple types list at least two comma-separated element types."
                );
            }

            tuple.elements.push_back(parse_type());
        } while (match(lexer::TokenType::Comma));

        const lexer::Token& closing = consume(
            lexer::TokenType::RightParen,
            "expected ')' after tuple element types",
            "Close the tuple type with ')'."
        );

        tuple.span = support::SourceSpan{opening.span.start, closing.span.end};
        return tuple;
    }

    if (match(lexer::TokenType::Amp)) {
        const lexer::Token ampersand = previous();
        const bool mutable_reference = match(lexer::TokenType::Mut);
        const lexer::Token& pointee = consume(
            lexer::TokenType::Identifier,
            "expected 'str' after '&'",
            "The only reference types currently supported are '&str' and "
            "'&mut str'."
        );

        if (pointee.lexeme != "str") {
            fail(
                diagnostics::parse_codes::expected_type,
                "unsupported reference type '&" +
                    std::string(mutable_reference ? "mut " : "") +
                    pointee.lexeme + "'",
                support::SourceSpan{ampersand.span.start, pointee.span.end},
                "String references are written '&str' or '&mut str'."
            );
        }

        return ast::Type{
            mutable_reference ? types::TypeKind::StrMutRef
                              : types::TypeKind::StrRef,
            support::SourceSpan{ampersand.span.start, pointee.span.end}
        };
    }

    if (!check(lexer::TokenType::Identifier)) {
        fail(
            diagnostics::parse_codes::expected_type,
            std::string("expected a type, found ") + describe(current()),
            current().span,
            "SAOFARA 0.1.0 supports primitive types, references, tuples, "
            "arrays and declared struct types."
        );
    }

    const lexer::Token token = advance();
    const auto kind = types::primitive_type_from_name(token.lexeme);

    if (kind) {
        return ast::Type{*kind, token.span};
    }

    ast::Type named;
    named.kind = types::TypeKind::Struct;
    named.struct_name = token.lexeme;
    named.is_type_parameter = std::find(
        active_type_parameters_.begin(),
        active_type_parameters_.end(),
        token.lexeme
    ) != active_type_parameters_.end();
    named.span = token.span;
    return named;
}

ast::ExprPtr Parser::make_expr(ast::Expr expression) {
    consume_node(expression.span);
    return std::make_unique<ast::Expr>(std::move(expression));
}

ast::StmtPtr Parser::make_stmt(ast::Stmt statement) {
    consume_node(statement.span);
    return std::make_unique<ast::Stmt>(std::move(statement));
}

void Parser::consume_node(support::SourceSpan span) {
    ++ast_nodes_;

    if (ast_nodes_ <= limits_.max_ast_nodes) {
        return;
    }

    fail(
        diagnostics::parse_codes::node_limit,
        "AST node count exceeds the " +
            std::to_string(limits_.max_ast_nodes) + "-node limit",
        span,
        "Reduce the source size or raise the configurable compiler limit."
    );
}

void Parser::enter_depth(support::SourceSpan span) {
    ++parse_depth_;

    if (parse_depth_ <= limits_.max_parse_depth) {
        return;
    }

    fail(
        diagnostics::parse_codes::nesting_too_deep,
        "syntax nesting exceeds the " +
            std::to_string(limits_.max_parse_depth) + "-level limit",
        span,
        "Simplify the expression, type or block nesting."
    );
}

void Parser::leave_depth() noexcept {
    if (parse_depth_ > 0) {
        --parse_depth_;
    }
}

std::string Parser::parse_identifier(std::string_view role) {
    const lexer::Token& token = consume(
        lexer::TokenType::Identifier,
        "expected " + std::string(role),
        "Identifiers begin with a letter or underscore and contain letters, "
        "digits or underscores."
    );

    return token.lexeme;
}

} // namespace saofara::parser
