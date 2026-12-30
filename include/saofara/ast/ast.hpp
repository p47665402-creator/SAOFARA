#ifndef SAOFARA_AST_AST_HPP
#define SAOFARA_AST_AST_HPP

#include "saofara/lexer/token.hpp"
#include "saofara/support/source.hpp"
#include "saofara/types/type.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace saofara::ast {

using lexer::TokenType;
using support::SourceSpan;
using types::Type;
using types::TypeKind;

struct LiteralValue {
    enum class Kind {
        None,
        Bool,
        SignedInteger,
        UnsignedInteger,
        Float,
        String
    };

    Kind kind = Kind::None;
    bool boolean = false;
    std::int64_t signed_integer = 0;
    std::uint64_t unsigned_integer = 0;
    double floating = 0.0;
    std::string string;

    [[nodiscard]] bool has_value() const noexcept {
        return kind != Kind::None;
    }
};

struct Expr;
using ExprPtr = std::unique_ptr<Expr>;

struct IntegerLiteralExpr {
    std::string lexeme;
};

struct FloatLiteralExpr {
    std::string lexeme;
};

struct StringLiteralExpr {
    std::string lexeme;
};

struct BoolLiteralExpr {
    bool value = false;
};

struct IdentifierExpr {
    std::string name;
};

struct BorrowExpr {
    std::string name;
    SourceSpan name_span{};
    bool mutable_ = false;
};

struct MoveExpr {
    std::string name;
    SourceSpan name_span{};
};

struct CastExpr {
    ExprPtr operand;
    Type target_type{TypeKind::Invalid};
    SourceSpan as_span{};
};

struct UnaryExpr {
    TokenType op = TokenType::Invalid;
    ExprPtr operand;
};

struct BinaryExpr {
    TokenType op = TokenType::Invalid;
    ExprPtr left;
    ExprPtr right;
};

struct CallExpr {
    std::string callee;
    SourceSpan callee_span;
    std::vector<ExprPtr> arguments;
};

struct TupleLiteralExpr {
    std::vector<ExprPtr> elements;
};

struct TupleAccessExpr {
    ExprPtr base;
    std::size_t index = 0;
    SourceSpan index_span{};
};

struct ArrayLiteralExpr {
    std::vector<ExprPtr> elements;
};

struct ArrayAccessExpr {
    ExprPtr base;
    ExprPtr index;
    SourceSpan bracket_span{};
};

struct StructFieldInit {
    std::string name;
    SourceSpan name_span{};
    ExprPtr value;
    SourceSpan span{};
};

struct StructLiteralExpr {
    std::string name;
    SourceSpan name_span{};
    SourceSpan span{};
    std::vector<StructFieldInit> fields;
};

struct EnumVariantExpr {
    std::string enum_name;
    SourceSpan enum_span{};
    std::string variant;
    SourceSpan variant_span{};
    SourceSpan span{};
    std::vector<ExprPtr> arguments;
};

struct FieldAccessExpr {
    ExprPtr base;
    std::string field;
    SourceSpan field_span{};
};

struct Pattern;
using PatternPtr = std::unique_ptr<Pattern>;

struct Pattern {
    enum class Kind {
        Wildcard,
        Binding,
        Variant
    };

    Kind kind = Kind::Wildcard;
    SourceSpan span{};
    std::string name;
    SourceSpan name_span{};
    std::string variant;
    SourceSpan variant_span{};
    std::vector<PatternPtr> subpatterns;
    Type type{TypeKind::Invalid};
};

struct MatchArm {
    PatternPtr pattern;
    SourceSpan arrow_span{};
    ExprPtr body;
    SourceSpan span{};
};

struct MatchExpr {
    ExprPtr scrutinee;
    SourceSpan match_span{};
    SourceSpan span{};
    std::vector<MatchArm> arms;
};

struct Expr {
    using Node = std::variant<
        IntegerLiteralExpr,
        FloatLiteralExpr,
        StringLiteralExpr,
        BoolLiteralExpr,
        IdentifierExpr,
        BorrowExpr,
        MoveExpr,
        CastExpr,
        UnaryExpr,
        BinaryExpr,
        CallExpr,
        TupleLiteralExpr,
        TupleAccessExpr,
        ArrayLiteralExpr,
        ArrayAccessExpr,
        StructLiteralExpr,
        EnumVariantExpr,
        FieldAccessExpr,
        MatchExpr
    >;

    Expr() = default;

    Expr(SourceSpan source_span, Node expression_node)
        : span(source_span),
          node(std::move(expression_node)) {
    }

    SourceSpan span{};
    Node node;
    Type type{TypeKind::Invalid};
    LiteralValue constant;
};

struct Stmt;
using StmtPtr = std::unique_ptr<Stmt>;

struct Block {
    SourceSpan span{};
    std::vector<StmtPtr> statements;
};

struct LetStmt {
    std::string name;
    SourceSpan name_span;
    Type type{TypeKind::Invalid};
    bool mutable_ = false;
    ExprPtr initializer;
};

struct AssignStmt {
    std::string name;
    SourceSpan name_span;
    ExprPtr value;
};

struct ReturnStmt {
    SourceSpan keyword_span;
    ExprPtr value;
};

struct IfStmt {
    ExprPtr condition;
    std::unique_ptr<Block> then_block;
    std::unique_ptr<Block> else_block;
};

struct WhileStmt {
    ExprPtr condition;
    std::unique_ptr<Block> body;
};

struct ExprStmt {
    ExprPtr expression;
};

struct BlockStmt {
    std::unique_ptr<Block> block;
};

struct Stmt {
    SourceSpan span{};
    std::variant<
        LetStmt,
        AssignStmt,
        ReturnStmt,
        IfStmt,
        WhileStmt,
        ExprStmt,
        BlockStmt
    > node;
};

struct StructFieldDecl {
    std::string name;
    SourceSpan name_span{};
    Type type{TypeKind::Invalid};
    SourceSpan span{};
};

struct StructDecl {
    std::string name;
    SourceSpan name_span{};
    SourceSpan span{};
    std::vector<StructFieldDecl> fields;
};

struct EnumVariantDecl {
    std::string name;
    SourceSpan name_span{};
    std::vector<Type> payload_types;
    SourceSpan span{};
};

struct EnumDecl {
    std::string name;
    SourceSpan name_span{};
    SourceSpan span{};
    std::vector<EnumVariantDecl> variants;
};

struct Parameter {
    std::string name;
    SourceSpan span;
    Type type{TypeKind::Invalid};
};

enum class ContractKind {
    Requires,
    Ensures
};

struct ContractClause {
    ContractKind kind = ContractKind::Requires;
    SourceSpan span{};
    ExprPtr condition;
};

struct TypeParameter {
    std::string name;
    SourceSpan span{};
};

struct FunctionDecl {
    std::string name;
    SourceSpan name_span;
    SourceSpan span;
    std::vector<TypeParameter> type_parameters;
    std::vector<Parameter> parameters;
    Type return_type{TypeKind::Unit};
    bool has_explicit_return_type = false;
    std::vector<ContractClause> contracts;
    std::unique_ptr<Block> body;
};

struct GlobalDecl {
    std::string name;
    SourceSpan name_span;
    SourceSpan span;
    Type type{TypeKind::Invalid};
    bool mutable_ = false;
    ExprPtr initializer;
};

struct Program {
    std::string source_name;
    std::vector<StructDecl> structs;
    std::vector<EnumDecl> enums;
    std::vector<GlobalDecl> globals;
    std::vector<FunctionDecl> functions;
};

} // namespace saofara::ast

#endif // SAOFARA_AST_AST_HPP
