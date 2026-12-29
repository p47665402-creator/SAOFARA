#include "saofara/protocol/export.hpp"

#include "saofara/backend/sandbox.hpp"

#include <cstdint>
#include <iomanip>
#include <initializer_list>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara::protocol {

namespace {

[[nodiscard]] json::Value string_array(
    std::initializer_list<std::string_view> values
) {
    json::Value result = json::Value::array();

    for (const std::string_view value : values) {
        result.push(json::Value::string(std::string(value)));
    }

    return result;
}

[[nodiscard]] std::string type_text(const types::Type& type) {
    return types::format_type(type);
}

[[nodiscard]] std::string function_type(const ast::FunctionDecl& function) {
    std::string result = "fn(";

    for (std::size_t index = 0; index < function.parameters.size(); ++index) {
        if (index != 0) {
            result += ", ";
        }

        result += type_text(function.parameters[index].type);
    }

    result += ')';

    if (function.return_type.kind != types::TypeKind::Unit) {
        result += " -> " + type_text(function.return_type);
    }

    return result;
}

[[nodiscard]] std::string_view instruction_kind_name(ir::InstructionKind kind) {
    switch (kind) {
        case ir::InstructionKind::Constant: return "constant";
        case ir::InstructionKind::Unary: return "unary";
        case ir::InstructionKind::Binary: return "binary";
        case ir::InstructionKind::Cast: return "cast";
        case ir::InstructionKind::Call: return "call";
        case ir::InstructionKind::LoadGlobal: return "load_global";
        case ir::InstructionKind::StoreGlobal: return "store_global";
        case ir::InstructionKind::Alloca: return "alloca";
        case ir::InstructionKind::LoadLocal: return "load_local";
        case ir::InstructionKind::StoreLocal: return "store_local";
        case ir::InstructionKind::StoreIndirect: return "store_indirect";
        case ir::InstructionKind::Tuple: return "tuple";
        case ir::InstructionKind::Extract: return "extract";
        case ir::InstructionKind::Array: return "array";
        case ir::InstructionKind::ArrayGet: return "array_get";
        case ir::InstructionKind::Struct: return "struct";
        case ir::InstructionKind::Field: return "field";
        case ir::InstructionKind::EnumConstruct: return "enum_construct";
        case ir::InstructionKind::EnumTag: return "enum_tag";
        case ir::InstructionKind::EnumPayload: return "enum_payload";
        case ir::InstructionKind::Phi: return "phi";
    }

    return "unknown";
}

[[nodiscard]] std::string_view terminator_kind_name(
    ir::TerminatorKind kind
) {
    switch (kind) {
        case ir::TerminatorKind::None: return "none";
        case ir::TerminatorKind::Branch: return "branch";
        case ir::TerminatorKind::ConditionalBranch:
            return "conditional_branch";
        case ir::TerminatorKind::ConditionalTrap:
            return "conditional_trap";
        case ir::TerminatorKind::Return: return "return";
        case ir::TerminatorKind::Unreachable: return "unreachable";
    }

    return "unknown";
}

[[nodiscard]] std::string_view operator_name(lexer::TokenType op) {
    switch (op) {
        case lexer::TokenType::Plus: return "add";
        case lexer::TokenType::Minus: return "sub";
        case lexer::TokenType::Star: return "mul";
        case lexer::TokenType::Slash: return "div";
        case lexer::TokenType::Percent: return "rem";
        case lexer::TokenType::EqualEqual: return "eq";
        case lexer::TokenType::BangEqual: return "ne";
        case lexer::TokenType::Less: return "lt";
        case lexer::TokenType::LessEqual: return "le";
        case lexer::TokenType::Greater: return "gt";
        case lexer::TokenType::GreaterEqual: return "ge";
        case lexer::TokenType::AndAnd: return "and";
        case lexer::TokenType::OrOr: return "or";
        case lexer::TokenType::Bang: return "not";
        case lexer::TokenType::Amp: return "borrow";
        default: return "invalid";
    }
}

[[nodiscard]] std::string literal_text(const ast::LiteralValue& literal) {
    switch (literal.kind) {
        case ast::LiteralValue::Kind::SignedInteger:
            return std::to_string(literal.signed_integer);
        case ast::LiteralValue::Kind::UnsignedInteger:
            return std::to_string(literal.unsigned_integer);
        case ast::LiteralValue::Kind::Float: {
            std::ostringstream output;
            output << std::setprecision(17) << literal.floating;
            return output.str();
        }
        case ast::LiteralValue::Kind::Bool:
            return literal.boolean ? "true" : "false";
        case ast::LiteralValue::Kind::String:
            return literal.string;
        case ast::LiteralValue::Kind::None:
            return {};
    }

    return {};
}

[[nodiscard]] std::string_view literal_kind_name(
    ast::LiteralValue::Kind kind
) {
    switch (kind) {
        case ast::LiteralValue::Kind::Bool: return "bool";
        case ast::LiteralValue::Kind::SignedInteger: return "signed_integer";
        case ast::LiteralValue::Kind::UnsignedInteger:
            return "unsigned_integer";
        case ast::LiteralValue::Kind::Float: return "float";
        case ast::LiteralValue::Kind::String: return "string";
        case ast::LiteralValue::Kind::None: return "none";
    }

    return "none";
}

[[nodiscard]] json::Value literal_value(const ast::LiteralValue& literal) {
    if (literal.kind == ast::LiteralValue::Kind::None) {
        return json::Value::null();
    }

    json::Value result = json::Value::object();
    result.set(
        "kind",
        json::Value::string(std::string(literal_kind_name(literal.kind)))
    );

    if (literal.kind == ast::LiteralValue::Kind::Bool) {
        result.set("value", json::Value::boolean(literal.boolean));
    } else {
        result.set("value", json::Value::string(literal_text(literal)));
    }

    return result;
}

[[nodiscard]] std::string block_label(ir::BlockId block) {
    return block == ir::invalid_block
        ? std::string()
        : "bb" + std::to_string(block);
}

[[nodiscard]] json::Value block_ref(ir::BlockId block) {
    return block == ir::invalid_block
        ? json::Value::null()
        : json::Value::string(block_label(block));
}

[[nodiscard]] json::Value value_ref(ir::ValueId value) {
    return value == ir::invalid_value
        ? json::Value::null()
        : json::Value::number(static_cast<std::uint64_t>(value));
}

[[nodiscard]] json::Value instruction_value(const ir::Instruction& instruction) {
    json::Value result = json::Value::object();
    result.set(
        "kind",
        json::Value::string(std::string(instruction_kind_name(instruction.kind)))
    );
    result.set("result", value_ref(instruction.result));
    result.set("type", json::Value::string(type_text(instruction.type)));
    result.set(
        "op",
        instruction.op == lexer::TokenType::Invalid
            ? json::Value::null()
            : json::Value::string(std::string(operator_name(instruction.op)))
    );
    result.set(
        "symbol",
        instruction.symbol.empty()
            ? json::Value::null()
            : json::Value::string(instruction.symbol)
    );

    json::Value operands = json::Value::array();
    for (const ir::ValueId operand : instruction.operands) {
        operands.push(value_ref(operand));
    }
    result.set("operands", std::move(operands));
    result.set("literal", literal_value(instruction.literal));

    json::Value incoming = json::Value::array();
    for (const ir::PhiIncoming& edge : instruction.incoming) {
        json::Value entry = json::Value::object();
        entry.set("value", value_ref(edge.value));
        entry.set("block", block_ref(edge.block));
        incoming.push(std::move(entry));
    }
    result.set("incoming", std::move(incoming));
    result.set("span", span_value(instruction.span));
    return result;
}

[[nodiscard]] json::Value terminator_value(const ir::Terminator& terminator) {
    json::Value result = json::Value::object();
    result.set(
        "kind",
        json::Value::string(std::string(terminator_kind_name(terminator.kind)))
    );
    result.set("condition", value_ref(terminator.condition));
    result.set("target", block_ref(terminator.target));
    result.set("false_target", block_ref(terminator.false_target));
    result.set("value", value_ref(terminator.value));
    result.set(
        "symbol",
        terminator.symbol.empty()
            ? json::Value::null()
            : json::Value::string(terminator.symbol)
    );
    result.set("span", span_value(terminator.span));
    return result;
}

[[nodiscard]] json::Value block_value(const ir::BasicBlock& block) {
    json::Value result = json::Value::object();
    result.set("id", json::Value::string(block_label(block.id)));
    result.set("name", json::Value::string(block.name));

    json::Value instructions = json::Value::array();
    for (const ir::Instruction& instruction : block.instructions) {
        instructions.push(instruction_value(instruction));
    }
    result.set("instructions", std::move(instructions));
    result.set("terminator", terminator_value(block.terminator));
    result.set("span", span_value(block.span));
    return result;
}

[[nodiscard]] json::Value function_value(const ir::Function& function) {
    json::Value result = json::Value::object();
    result.set("name", json::Value::string(function.name));
    result.set(
        "return_type",
        json::Value::string(type_text(function.return_type))
    );
    result.set("entry", block_ref(function.entry));

    json::Value parameters = json::Value::array();
    for (const ir::Parameter& parameter : function.parameters) {
        json::Value entry = json::Value::object();
        entry.set("name", json::Value::string(parameter.name));
        entry.set("value", value_ref(parameter.value));
        entry.set("type", json::Value::string(type_text(parameter.type)));
        parameters.push(std::move(entry));
    }
    result.set("parameters", std::move(parameters));

    json::Value values = json::Value::array();
    for (std::size_t index = 0; index < function.value_types.size(); ++index) {
        json::Value entry = json::Value::object();
        entry.set(
            "id",
            json::Value::number(static_cast<std::uint64_t>(index))
        );
        entry.set(
            "type",
            json::Value::string(type_text(function.value_types[index]))
        );
        values.push(std::move(entry));
    }
    result.set("values", std::move(values));

    json::Value blocks = json::Value::array();
    for (const ir::BasicBlock& block : function.blocks) {
        blocks.push(block_value(block));
    }
    result.set("blocks", std::move(blocks));
    return result;
}

void collect_locals(
    const ast::Block& block,
    std::string_view function_name,
    std::int64_t scope_depth,
    json::Value& function_locals,
    json::Value& symbols
);

void collect_statement_locals(
    const ast::Stmt& statement,
    std::string_view function_name,
    std::int64_t scope_depth,
    json::Value& function_locals,
    json::Value& symbols
) {
    if (const auto* let_statement = std::get_if<ast::LetStmt>(&statement.node)) {
        json::Value local = json::Value::object();
        local.set("name", json::Value::string(let_statement->name));
        local.set(
            "type",
            json::Value::string(type_text(let_statement->type))
        );
        local.set("mutable", json::Value::boolean(let_statement->mutable_));
        local.set("scope_depth", json::Value::number(scope_depth));
        local.set("span", span_value(let_statement->name_span));
        function_locals.push(local);

        json::Value symbol = json::Value::object();
        symbol.set("kind", json::Value::string("local"));
        symbol.set("name", json::Value::string(let_statement->name));
        symbol.set(
            "type",
            json::Value::string(type_text(let_statement->type))
        );
        symbol.set("mutable", json::Value::boolean(let_statement->mutable_));
        symbol.set(
            "function",
            json::Value::string(std::string(function_name))
        );
        symbol.set("scope_depth", json::Value::number(scope_depth));
        symbol.set("span", span_value(let_statement->name_span));
        symbols.push(std::move(symbol));
        return;
    }

    if (const auto* if_statement = std::get_if<ast::IfStmt>(&statement.node)) {
        if (if_statement->then_block) {
            collect_locals(
                *if_statement->then_block,
                function_name,
                scope_depth + 1,
                function_locals,
                symbols
            );
        }

        if (if_statement->else_block) {
            collect_locals(
                *if_statement->else_block,
                function_name,
                scope_depth + 1,
                function_locals,
                symbols
            );
        }

        return;
    }

    if (const auto* while_statement =
            std::get_if<ast::WhileStmt>(&statement.node)) {
        if (while_statement->body) {
            collect_locals(
                *while_statement->body,
                function_name,
                scope_depth + 1,
                function_locals,
                symbols
            );
        }

        return;
    }

    if (const auto* block_statement =
            std::get_if<ast::BlockStmt>(&statement.node)) {
        if (block_statement->block) {
            collect_locals(
                *block_statement->block,
                function_name,
                scope_depth + 1,
                function_locals,
                symbols
            );
        }
    }
}

void collect_locals(
    const ast::Block& block,
    std::string_view function_name,
    std::int64_t scope_depth,
    json::Value& function_locals,
    json::Value& symbols
) {
    for (const auto& statement : block.statements) {
        collect_statement_locals(
            *statement,
            function_name,
            scope_depth,
            function_locals,
            symbols
        );
    }
}

[[nodiscard]] json::Value contract_value(const ast::ContractClause& contract) {
    json::Value result = json::Value::object();
    result.set(
        "kind",
        json::Value::string(
            contract.kind == ast::ContractKind::Requires
                ? "requires"
                : "ensures"
        )
    );
    result.set("span", span_value(contract.span));
    return result;
}

[[nodiscard]] json::Value function_inspection(
    const ast::FunctionDecl& function,
    json::Value& symbols
) {
    json::Value result = json::Value::object();
    result.set("name", json::Value::string(function.name));
    result.set("type", json::Value::string(function_type(function)));
    result.set(
        "return_type",
        json::Value::string(type_text(function.return_type))
    );

    json::Value symbol = json::Value::object();
    symbol.set("kind", json::Value::string("function"));
    symbol.set("name", json::Value::string(function.name));
    symbol.set("type", json::Value::string(function_type(function)));
    symbol.set("span", span_value(function.name_span));
    symbols.push(std::move(symbol));

    json::Value parameters = json::Value::array();
    for (const ast::Parameter& parameter : function.parameters) {
        json::Value entry = json::Value::object();
        entry.set("name", json::Value::string(parameter.name));
        entry.set("type", json::Value::string(type_text(parameter.type)));
        entry.set("span", span_value(parameter.span));
        parameters.push(entry);

        json::Value parameter_symbol = json::Value::object();
        parameter_symbol.set("kind", json::Value::string("parameter"));
        parameter_symbol.set("name", json::Value::string(parameter.name));
        parameter_symbol.set(
            "type",
            json::Value::string(type_text(parameter.type))
        );
        parameter_symbol.set(
            "function",
            json::Value::string(function.name)
        );
        parameter_symbol.set("span", span_value(parameter.span));
        symbols.push(std::move(parameter_symbol));
    }
    result.set("parameters", std::move(parameters));

    json::Value contracts = json::Value::array();
    for (const ast::ContractClause& contract : function.contracts) {
        contracts.push(contract_value(contract));
    }
    result.set("contracts", std::move(contracts));

    json::Value locals = json::Value::array();
    if (function.body) {
        collect_locals(*function.body, function.name, 0, locals, symbols);
    }
    result.set("locals", std::move(locals));
    return result;
}

[[nodiscard]] json::Value type_value(std::string_view name, std::string_view category) {
    json::Value result = json::Value::object();
    result.set("name", json::Value::string(std::string(name)));
    result.set("category", json::Value::string(std::string(category)));
    const bool primitive = name != "unit";
    const bool move_only = name == "str" || name == "&mut str";
    result.set("copyable", json::Value::boolean(primitive && !move_only));
    result.set("move_only", json::Value::boolean(move_only));
    result.set("primitive", json::Value::boolean(primitive));
    return result;
}

} // namespace

json::Value span_value(const support::SourceSpan& span) {
    json::Value start = json::Value::object();
    start.set(
        "offset",
        json::Value::number(static_cast<std::uint64_t>(span.start.offset))
    );
    start.set(
        "line",
        json::Value::number(static_cast<std::uint64_t>(span.start.line))
    );
    start.set(
        "column",
        json::Value::number(static_cast<std::uint64_t>(span.start.column))
    );

    json::Value end = json::Value::object();
    end.set(
        "offset",
        json::Value::number(static_cast<std::uint64_t>(span.end.offset))
    );
    end.set(
        "line",
        json::Value::number(static_cast<std::uint64_t>(span.end.line))
    );
    end.set(
        "column",
        json::Value::number(static_cast<std::uint64_t>(span.end.column))
    );

    json::Value result = json::Value::object();
    result.set("start", std::move(start));
    result.set("end", std::move(end));
    return result;
}

json::Value diagnostic_value(const diagnostics::Diagnostic& diagnostic) {
    json::Value result = json::Value::object();
    result.set("code", json::Value::string(diagnostic.code));
    result.set(
        "severity",
        json::Value::string(
            std::string(diagnostics::severity_name(diagnostic.severity))
        )
    );
    result.set(
        "phase",
        json::Value::string(
            std::string(diagnostics::phase_name(diagnostic.phase))
        )
    );
    result.set("message", json::Value::string(diagnostic.message));
    result.set("explanation", json::Value::string(diagnostic.explanation));
    result.set("source", json::Value::string(diagnostic.source));
    result.set("range", span_value(diagnostic.range));
    result.set("related", json::Value::array());

    json::Value suggestions = json::Value::array();
    if (!diagnostic.explanation.empty()) {
        json::Value suggestion = json::Value::object();
        suggestion.set(
            "message",
            json::Value::string(diagnostic.explanation)
        );
        suggestions.push(std::move(suggestion));
    }
    result.set("suggestions", std::move(suggestions));
    return result;
}

json::Value diagnostic_message(
    const diagnostics::Diagnostic& diagnostic,
    std::string_view request_id
) {
    json::Value result = json::Value::object();
    result.set(
        "protocol_version",
        json::Value::string(std::string(PROTOCOL_VERSION))
    );
    result.set("language", json::Value::string(std::string(LANGUAGE_NAME)));
    result.set(
        "language_version",
        json::Value::string(std::string(LANGUAGE_VERSION))
    );
    result.set("request_id", json::Value::string(std::string(request_id)));
    result.set("kind", json::Value::string("diagnostic"));
    result.set("diagnostic", diagnostic_value(diagnostic));
    return result;
}

json::Value diagnostics_array(
    const std::vector<diagnostics::Diagnostic>& diagnostics
) {
    json::Value result = json::Value::array();

    for (const auto& diagnostic : diagnostics) {
        result.push(diagnostic_value(diagnostic));
    }

    return result;
}

json::Value analysis_result(
    bool valid,
    const std::vector<diagnostics::Diagnostic>& diagnostics
) {
    json::Value result = json::Value::object();
    result.set("valid", json::Value::boolean(valid));
    result.set("diagnostics", diagnostics_array(diagnostics));
    return result;
}

json::Value success_response(
    std::string_view request_id,
    std::string_view operation,
    json::Value result
) {
    json::Value response = json::Value::object();
    response.set(
        "protocol_version",
        json::Value::string(std::string(PROTOCOL_VERSION))
    );
    response.set("language", json::Value::string(std::string(LANGUAGE_NAME)));
    response.set(
        "language_version",
        json::Value::string(std::string(LANGUAGE_VERSION))
    );
    response.set(
        "request_id",
        json::Value::string(std::string(request_id))
    );
    response.set("kind", json::Value::string("response"));
    response.set(
        "operation",
        json::Value::string(std::string(operation))
    );
    response.set("status", json::Value::string("success"));
    response.set("result", std::move(result));
    return response;
}

json::Value error_response(
    std::string_view request_id,
    std::string_view operation,
    std::string_view code,
    std::string_view message
) {
    json::Value error = json::Value::object();
    error.set("code", json::Value::string(std::string(code)));
    error.set("message", json::Value::string(std::string(message)));

    json::Value response = json::Value::object();
    response.set(
        "protocol_version",
        json::Value::string(std::string(PROTOCOL_VERSION))
    );
    response.set("language", json::Value::string(std::string(LANGUAGE_NAME)));
    response.set(
        "language_version",
        json::Value::string(std::string(LANGUAGE_VERSION))
    );
    response.set(
        "request_id",
        json::Value::string(std::string(request_id))
    );
    response.set("kind", json::Value::string("response"));
    response.set(
        "operation",
        json::Value::string(std::string(operation))
    );
    response.set("status", json::Value::string("error"));
    response.set("error", std::move(error));
    return response;
}

json::Value capabilities_value(bool llvm_backend) {
    json::Value result = json::Value::object();
    result.set(
        "diagnostic_formats",
        string_array({"human", "json", "jsonl"})
    );
    result.set("protocol_transport", json::Value::string("jsonl"));

    json::Value operations = json::Value::array();
    for (const auto& [name, supported] : std::vector<std::pair<
             std::string_view,
             bool
         >>{
             {"analyze", true},
             {"check", true},
             {"compile", true},
             {"validate", true},
             {"diagnostics", true},
             {"verify", true},
             {"inspect", true},
             {"format", false},
             {"capabilities", true},
         }) {
        json::Value operation = json::Value::object();
        operation.set("name", json::Value::string(std::string(name)));
        operation.set("supported", json::Value::boolean(supported));
        operations.push(std::move(operation));
    }
    result.set("operations", std::move(operations));

    result.set(
        "compiler_stages",
        string_array({
            "lexer",
            "parser",
            "semantic_analysis",
            "type_checking",
            "ownership_analysis",
            "sao_ir_lowering",
            "sao_ir_validation",
            "sao_ir_optimization",
            "contract_verification",
            "interpreter",
        })
    );

    json::Value backends = json::Value::object();
    backends.set("interpreter", json::Value::boolean(true));
    backends.set("sao_ir", json::Value::boolean(true));
    backends.set("llvm", json::Value::boolean(llvm_backend));
    result.set("backends", std::move(backends));

    json::Value features = string_array({
        "primitive_types",
        "move_only_str",
        "immutable_str_borrows",
        "mutable_str_borrows",
        "tuple_types",
        "fixed_size_arrays",
        "struct_types",
        "lexical_lifetimes",
        "functions",
        "recursion",
        "globals",
        "contracts",
        "sao_ir",
    });

    if (llvm_backend) {
        features.push(json::Value::string("native_backend"));
    }

    const saofara::backend::SandboxCapabilities sandbox =
        saofara::backend::probe_sandbox();

    if (sandbox.mandatory_satisfied) {
        features.push(json::Value::string("native_sandbox"));
    }

    result.set("language_features", std::move(features));

    json::Value native_sandbox = json::Value::object();
    native_sandbox.set(
        "backend",
        json::Value::string(sandbox.backend)
    );
    native_sandbox.set(
        "required_available",
        json::Value::boolean(sandbox.mandatory_satisfied)
    );
    native_sandbox.set(
        "filesystem_restriction",
        json::Value::boolean(sandbox.filesystem_restriction)
    );
    native_sandbox.set(
        "syscall_filter",
        json::Value::boolean(sandbox.syscall_filter)
    );
    native_sandbox.set(
        "process_containment",
        json::Value::boolean(sandbox.process_containment)
    );
    native_sandbox.set(
        "resource_limits",
        json::Value::boolean(sandbox.resource_limits)
    );
    native_sandbox.set(
        "detail",
        json::Value::string(sandbox.detail)
    );
    result.set("native_sandbox", std::move(native_sandbox));

    return result;
}

json::Value inspect_program(const ast::Program& program, bool llvm_backend) {
    json::Value result = json::Value::object();
    result.set("source", json::Value::string(program.source_name));
    result.set("capabilities", capabilities_value(llvm_backend));

    json::Value types = json::Value::array();
    types.push(type_value("unit", "unit"));
    types.push(type_value("bool", "primitive"));
    types.push(type_value("i8", "primitive"));
    types.push(type_value("i16", "primitive"));
    types.push(type_value("i32", "primitive"));
    types.push(type_value("i64", "primitive"));
    types.push(type_value("u8", "primitive"));
    types.push(type_value("u16", "primitive"));
    types.push(type_value("u32", "primitive"));
    types.push(type_value("u64", "primitive"));
    types.push(type_value("f32", "primitive"));
    types.push(type_value("f64", "primitive"));
    types.push(type_value("str", "primitive"));
    types.push(type_value("&str", "reference"));
    types.push(type_value("&mut str", "reference"));
    types.push(type_value("tuple", "aggregate"));
    types.push(type_value("array", "aggregate"));
    types.push(type_value("struct", "aggregate"));
    types.push(type_value("enum", "aggregate"));
    result.set("types", std::move(types));

    json::Value structs = json::Value::array();

    for (const ast::StructDecl& declaration : program.structs) {
        json::Value entry = json::Value::object();
        entry.set("name", json::Value::string(declaration.name));
        entry.set("span", span_value(declaration.name_span));

        json::Value fields = json::Value::array();
        for (const ast::StructFieldDecl& field : declaration.fields) {
            json::Value field_entry = json::Value::object();
            field_entry.set("name", json::Value::string(field.name));
            field_entry.set("type", json::Value::string(type_text(field.type)));
            field_entry.set("span", span_value(field.name_span));
            fields.push(std::move(field_entry));
        }

        entry.set("fields", std::move(fields));
        structs.push(std::move(entry));
    }

    result.set("structs", std::move(structs));

    json::Value enums = json::Value::array();
    for (const ast::EnumDecl& declaration : program.enums) {
        json::Value entry = json::Value::object();
        entry.set("name", json::Value::string(declaration.name));
        entry.set("span", span_value(declaration.name_span));

        json::Value variants = json::Value::array();
        for (const ast::EnumVariantDecl& variant : declaration.variants) {
            json::Value variant_entry = json::Value::object();
            variant_entry.set("name", json::Value::string(variant.name));
            variant_entry.set("span", span_value(variant.name_span));

            json::Value payload_types = json::Value::array();
            for (const types::Type& payload : variant.payload_types) {
                payload_types.push(
                    json::Value::string(type_text(payload))
                );
            }
            variant_entry.set("payload_types", std::move(payload_types));
            variants.push(std::move(variant_entry));
        }

        entry.set("variants", std::move(variants));
        enums.push(std::move(entry));
    }
    result.set("enums", std::move(enums));

    json::Value symbols = json::Value::array();
    json::Value globals = json::Value::array();

    for (const ast::GlobalDecl& global : program.globals) {
        json::Value entry = json::Value::object();
        entry.set("name", json::Value::string(global.name));
        entry.set("type", json::Value::string(type_text(global.type)));
        entry.set("mutable", json::Value::boolean(global.mutable_));
        entry.set("span", span_value(global.name_span));
        globals.push(entry);

        json::Value symbol = json::Value::object();
        symbol.set("kind", json::Value::string("global"));
        symbol.set("name", json::Value::string(global.name));
        symbol.set("type", json::Value::string(type_text(global.type)));
        symbol.set("mutable", json::Value::boolean(global.mutable_));
        symbol.set("span", span_value(global.name_span));
        symbols.push(std::move(symbol));
    }

    result.set("globals", std::move(globals));

    json::Value functions = json::Value::array();
    for (const ast::FunctionDecl& function : program.functions) {
        functions.push(function_inspection(function, symbols));
    }
    result.set("functions", std::move(functions));
    result.set("symbols", std::move(symbols));
    return result;
}

json::Value ir_module_value(const ir::Module& module) {
    json::Value result = json::Value::object();
    result.set("source", json::Value::string(module.source_name));

    json::Value enums = json::Value::array();
    for (const ir::EnumDefinition& definition : module.enums) {
        json::Value entry = json::Value::object();
        entry.set("name", json::Value::string(definition.name));
        entry.set("span", span_value(definition.span));

        json::Value variants = json::Value::array();
        for (const ir::EnumVariant& variant : definition.variants) {
            json::Value variant_entry = json::Value::object();
            variant_entry.set("name", json::Value::string(variant.name));
            variant_entry.set("span", span_value(variant.span));

            json::Value payload_types = json::Value::array();
            for (const types::Type& payload : variant.payload_types) {
                payload_types.push(
                    json::Value::string(type_text(payload))
                );
            }
            variant_entry.set("payload_types", std::move(payload_types));
            variants.push(std::move(variant_entry));
        }

        entry.set("variants", std::move(variants));
        enums.push(std::move(entry));
    }
    result.set("enums", std::move(enums));

    json::Value globals = json::Value::array();
    for (const ir::Global& global : module.globals) {
        json::Value entry = json::Value::object();
        entry.set("name", json::Value::string(global.name));
        entry.set("type", json::Value::string(type_text(global.type)));
        entry.set("mutable", json::Value::boolean(global.mutable_));
        entry.set("span", span_value(global.span));
        globals.push(std::move(entry));
    }
    result.set("globals", std::move(globals));

    json::Value functions = json::Value::array();
    for (const ir::Function& function : module.functions) {
        functions.push(function_value(function));
    }
    result.set("functions", std::move(functions));
    return result;
}

} // namespace saofara::protocol
