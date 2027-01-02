#include "saofara/ir/lowerer.hpp"

#include <algorithm>
#include <optional>
#include <utility>
#include <variant>

namespace saofara::ir {

namespace {

Operator to_ir_operator(lexer::TokenType op) {
    switch (op) {
        case lexer::TokenType::Plus: return Operator::Add;
        case lexer::TokenType::Minus: return Operator::Subtract;
        case lexer::TokenType::Star: return Operator::Multiply;
        case lexer::TokenType::Slash: return Operator::Divide;
        case lexer::TokenType::Percent: return Operator::Remainder;
        case lexer::TokenType::EqualEqual: return Operator::Equal;
        case lexer::TokenType::BangEqual: return Operator::NotEqual;
        case lexer::TokenType::Less: return Operator::Less;
        case lexer::TokenType::LessEqual: return Operator::LessEqual;
        case lexer::TokenType::Greater: return Operator::Greater;
        case lexer::TokenType::GreaterEqual: return Operator::GreaterEqual;
        case lexer::TokenType::AndAnd: return Operator::LogicalAnd;
        case lexer::TokenType::OrOr: return Operator::LogicalOr;
        case lexer::TokenType::Bang: return Operator::LogicalNot;
        case lexer::TokenType::Amp: return Operator::Borrow;
        default: return Operator::Invalid;
    }
}

bool is_literal_expression(const ast::Expr& expression) {
    return std::holds_alternative<ast::IntegerLiteralExpr>(expression.node) ||
           std::holds_alternative<ast::FloatLiteralExpr>(expression.node) ||
           std::holds_alternative<ast::StringLiteralExpr>(expression.node) ||
           std::holds_alternative<ast::BoolLiteralExpr>(expression.node);
}

LiteralValue zero_literal(TypeKind kind) {
    LiteralValue literal;

    if (kind == TypeKind::Bool) {
        literal.kind = LiteralValue::Kind::Bool;
    } else if (types::is_unsigned_integer(kind)) {
        literal.kind = LiteralValue::Kind::UnsignedInteger;
    } else if (types::is_signed_integer(kind)) {
        literal.kind = LiteralValue::Kind::SignedInteger;
    } else if (types::is_float(kind)) {
        literal.kind = LiteralValue::Kind::Float;
    } else if (kind == TypeKind::Str) {
        literal.kind = LiteralValue::Kind::String;
    }

    return literal;
}

LiteralValue to_ir_literal(const ast::LiteralValue& literal) {
    LiteralValue result;

    switch (literal.kind) {
        case ast::LiteralValue::Kind::None:
            result.kind = LiteralValue::Kind::None;
            break;
        case ast::LiteralValue::Kind::Bool:
            result.kind = LiteralValue::Kind::Bool;
            break;
        case ast::LiteralValue::Kind::SignedInteger:
            result.kind = LiteralValue::Kind::SignedInteger;
            break;
        case ast::LiteralValue::Kind::UnsignedInteger:
            result.kind = LiteralValue::Kind::UnsignedInteger;
            break;
        case ast::LiteralValue::Kind::Float:
            result.kind = LiteralValue::Kind::Float;
            break;
        case ast::LiteralValue::Kind::String:
            result.kind = LiteralValue::Kind::String;
            break;
    }

    result.boolean = literal.boolean;
    result.signed_integer = literal.signed_integer;
    result.unsigned_integer = literal.unsigned_integer;
    result.floating = literal.floating;
    result.string = literal.string;
    return result;
}

} // namespace

Lowerer::Lowerer(const ast::Program& program)
    : program_(program) {
    module_.source_name = program_.source_name;

    std::vector<std::string> enum_names;
    enum_names.reserve(program_.enums.size());
    for (const auto& declaration : program_.enums) {
        enum_names.push_back(declaration.name);
    }

    for (const auto& declaration : program_.enums) {
        EnumDefinition definition;
        definition.name = declaration.name;
        definition.span = declaration.span;

        for (const auto& variant : declaration.variants) {
            EnumVariant lowered_variant;
            lowered_variant.name = variant.name;
            lowered_variant.payload_types.reserve(variant.payload_types.size());

            for (Type payload_type : variant.payload_types) {
                // The parser represents named types as Struct until semantic
                // resolution. Enum payload declarations must use the resolved
                // enum identity in IR, otherwise a value of Inner cannot match
                // the still-unresolved Struct(Inner) payload metadata.
                if (payload_type.kind == TypeKind::Struct &&
                    !payload_type.struct_name.empty() &&
                    std::find(enum_names.begin(), enum_names.end(),
                              payload_type.struct_name) != enum_names.end()) {
                    payload_type.kind = TypeKind::Enum;
                    payload_type.enum_name = payload_type.struct_name;
                    payload_type.struct_name.clear();
                }

                lowered_variant.payload_types.push_back(std::move(payload_type));
            }

            lowered_variant.span = variant.span;
            definition.variants.push_back(std::move(lowered_variant));
        }

        module_.enums.push_back(std::move(definition));
    }

    for (const auto& global : program_.globals) {
        Global entry;
        entry.name = global.name;
        entry.type = global.type;
        entry.mutable_ = global.mutable_;
        entry.span = global.span;
        module_.globals.push_back(std::move(entry));
        globals_.emplace(global.name, &global);
    }

    for (const auto& function_declaration : program_.functions) {
        // Generic declarations are templates, not executable IR functions.
        // They become ordinary functions only after semantic specialization.
        if (function_declaration.type_parameters.empty()) {
            functions_.emplace(function_declaration.name, &function_declaration);
        }
    }
}

LoweringResult Lowerer::lower() {
    global_initializer_name_ = unique_global_initializer_name();

    for (const auto& declaration : program_.functions) {
        // Never leak unresolved type parameters into SAO-IR. The M7
        // specialization pass will emit concrete instances in a later stage.
        if (!declaration.type_parameters.empty()) {
            continue;
        }
        lower_function(declaration);
    }

    lower_global_initializer();

    LoweringResult result;
    result.ok = diagnostics_.empty();
    result.module = std::move(module_);
    result.diagnostics = std::move(diagnostics_);
    return result;
}

Function& Lowerer::function() {
    return module_.functions[current_function_];
}

const Function& Lowerer::function() const {
    return module_.functions[current_function_];
}

BasicBlock* Lowerer::block() {
    return function().find_block(current_block_);
}

const BasicBlock* Lowerer::block() const {
    return function().find_block(current_block_);
}

ValueId Lowerer::create_value(Type type) {
    return function().add_value(type);
}

void Lowerer::emit(Instruction instruction) {
    BasicBlock* target = block();

    if (target == nullptr) {
        error(
            diagnostics::ir_codes::lowering_failure,
            "cannot emit an instruction outside a basic block",
            instruction.span,
            "IR lowering reached an internal state without a current block."
        );
        return;
    }

    target->instructions.push_back(std::move(instruction));
}

void Lowerer::terminate(Terminator terminator) {
    BasicBlock* target = block();

    if (target == nullptr) {
        error(
            diagnostics::ir_codes::lowering_failure,
            "cannot terminate a missing basic block",
            terminator.span,
            "IR lowering reached an internal state without a current block."
        );
        return;
    }

    target->terminator = std::move(terminator);
    current_block_ = invalid_block;
}

BlockId Lowerer::start_block(std::string name) {
    current_block_ = function().add_block(std::move(name));
    return current_block_;
}

void Lowerer::lower_function(const ast::FunctionDecl& declaration) {
    Function lowered;
    lowered.id = static_cast<FunctionId>(module_.functions.size());
    lowered.name = declaration.name;
    lowered.return_type = declaration.return_type;
    module_.functions.push_back(std::move(lowered));

    current_function_ = static_cast<FunctionId>(module_.functions.size() - 1);
    current_block_ = invalid_block;
    current_declaration_ = &declaration;

    mutable_borrow_names_.clear();

    if (declaration.body) {
        collect_mutable_borrow_names(*declaration.body);
    }

    Env env;

    for (const auto& parameter : declaration.parameters) {
        const ValueId value = create_value(parameter.type);
        function().parameters.push_back(
            Parameter{value, parameter.name, parameter.type}
        );
        env[parameter.name] = Binding{value, invalid_value, parameter.type};
    }

    (void)start_block("entry");
    lower_contract_checks(declaration, env);

    if (!declaration.body) {
        error(
            diagnostics::ir_codes::lowering_failure,
            "function '" + declaration.name + "' has no body",
            declaration.span,
            "The parser must provide a body before IR lowering."
        );
        return;
    }

    lower_block(*declaration.body, env, false);

    if (current_block_ != invalid_block) {
        if (declaration.return_type.kind == TypeKind::Unit) {
            lower_checked_return(invalid_value, env, declaration.span);
        } else {
            terminate(Terminator{
                TerminatorKind::Unreachable,
                invalid_value,
                invalid_block,
                invalid_block,
                invalid_value,
                declaration.span,
                {}
            });
        }
    }

    current_declaration_ = nullptr;
}

void Lowerer::lower_contract_checks(
    const ast::FunctionDecl& declaration,
    Env& env
) {
    for (const auto& contract : declaration.contracts) {
        if (contract.kind != ast::ContractKind::Requires ||
            !contract.condition ||
            current_block_ == invalid_block) {
            continue;
        }

        const ValueId condition = lower_expression(*contract.condition, env);
        emit_contract_check(condition, "precondition", contract.span);
    }
}

void Lowerer::lower_global_initializer() {
    if (program_.globals.empty()) {
        return;
    }

    Function lowered;
    lowered.id = static_cast<FunctionId>(module_.functions.size());
    lowered.name = global_initializer_name_;
    lowered.return_type = types::make_type(TypeKind::Unit);
    module_.functions.push_back(std::move(lowered));

    current_function_ = static_cast<FunctionId>(module_.functions.size() - 1);
    current_block_ = invalid_block;
    (void)start_block("entry");

    Env env;

    for (const auto& global : program_.globals) {
        if (!global.initializer) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "global '" + global.name + "' has no initializer",
                global.span,
                "Global variables require an initializer in SAOFARA 0.1.0."
            );
            continue;
        }

        const ValueId value = lower_expression(*global.initializer, env);

        if (value == invalid_value) {
            continue;
        }

        Instruction store;
        store.kind = InstructionKind::StoreGlobal;
        store.type = global.type;
        store.operands.push_back(value);
        store.symbol = global.name;
        store.span = global.initializer->span;
        emit(std::move(store));
    }

    emit_return(invalid_value, support::SourceSpan{});
}

void Lowerer::lower_block(
    const ast::Block& source_block,
    Env& env,
    bool create_scope
) {
    struct SavedBinding {
        std::string name;
        std::optional<Binding> previous;
    };

    std::vector<SavedBinding> saved;

    if (create_scope) {
        for (const auto& statement : source_block.statements) {
            const auto* declaration = std::get_if<ast::LetStmt>(&statement->node);

            if (declaration == nullptr) {
                continue;
            }

            const auto iterator = env.find(declaration->name);
            saved.push_back(SavedBinding{
                declaration->name,
                iterator == env.end()
                    ? std::nullopt
                    : std::optional<Binding>(iterator->second)
            });
        }
    }

    for (const auto& statement : source_block.statements) {
        if (current_block_ == invalid_block) {
            break;
        }

        lower_statement(*statement, env);
    }

    if (create_scope) {
        for (auto iterator = saved.rbegin(); iterator != saved.rend(); ++iterator) {
            if (iterator->previous.has_value()) {
                env[iterator->name] = *iterator->previous;
            } else {
                env.erase(iterator->name);
            }
        }
    }
}

void Lowerer::lower_statement(const ast::Stmt& statement, Env& env) {
    if (const auto* declaration = std::get_if<ast::LetStmt>(&statement.node)) {
        if (!declaration->initializer) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "let binding has no initializer",
                statement.span,
                "IR lowering expects a semantically valid initializer."
            );
            return;
        }

        const ValueId value = lower_expression(*declaration->initializer, env);

        if (value == invalid_value) {
            return;
        }

        Binding binding{value, invalid_value, declaration->type};

        if (mutable_borrow_names_.find(declaration->name) !=
            mutable_borrow_names_.end()) {
            binding.slot = create_value(types::make_type(TypeKind::StrMutRef));
            Instruction alloca;
            alloca.kind = InstructionKind::Alloca;
            alloca.type = types::make_type(TypeKind::StrMutRef);
            alloca.result = binding.slot;
            alloca.span = declaration->initializer->span;
            emit(std::move(alloca));
            emit_store_local(binding.slot, value, declaration->initializer->span);
        }

        env[declaration->name] = binding;
        return;
    }

    if (const auto* assignment = std::get_if<ast::AssignStmt>(&statement.node)) {
        const ValueId value = lower_expression(*assignment->value, env);

        if (value == invalid_value) {
            return;
        }

        const auto local = env.find(assignment->name);

        if (local != env.end()) {
            if (local->second.type.kind == TypeKind::StrMutRef) {
                Instruction store;
                store.kind = InstructionKind::StoreIndirect;
                store.type = types::make_type(TypeKind::Str);
                store.operands = {local->second.value, value};
                store.span = statement.span;
                emit(std::move(store));
            } else if (local->second.slot != invalid_value) {
                emit_store_local(local->second.slot, value, statement.span);
                local->second.value = value;
            } else {
                local->second.value = value;
            }

            return;
        }

        const auto global = globals_.find(assignment->name);

        if (global != globals_.end()) {
            Instruction store;
            store.kind = InstructionKind::StoreGlobal;
            store.type = global->second->type;
            store.operands.push_back(value);
            store.symbol = assignment->name;
            store.span = statement.span;
            emit(std::move(store));
            return;
        }

        error(
            diagnostics::ir_codes::lowering_failure,
            "assignment target '" + assignment->name + "' was not resolved",
            statement.span,
            "IR lowering expects semantic analysis to resolve every assignment."
        );
        return;
    }

    if (const auto* return_statement = std::get_if<ast::ReturnStmt>(&statement.node)) {
        ValueId value = invalid_value;

        if (return_statement->value) {
            value = lower_expression(*return_statement->value, env);
        }

        lower_checked_return(value, env, return_statement->keyword_span);
        return;
    }

    if (const auto* if_statement = std::get_if<ast::IfStmt>(&statement.node)) {
        lower_if(*if_statement, env);
        return;
    }

    if (const auto* while_statement = std::get_if<ast::WhileStmt>(&statement.node)) {
        lower_while(*while_statement, env);
        return;
    }

    if (const auto* expression_statement = std::get_if<ast::ExprStmt>(&statement.node)) {
        if (expression_statement->expression) {
            (void)lower_expression(*expression_statement->expression, env);
        }
        return;
    }

    if (const auto* block_statement = std::get_if<ast::BlockStmt>(&statement.node)) {
        if (block_statement->block) {
            lower_block(*block_statement->block, env, true);
        }
        return;
    }

    error(
        diagnostics::ir_codes::unsupported_construct,
        "unsupported statement during IR lowering",
        statement.span,
        "The statement kind is not part of the implemented SAO-IR lowering."
    );
}

void Lowerer::lower_if(const ast::IfStmt& statement, Env& env) {
    if (!statement.condition) {
        error(
            diagnostics::ir_codes::lowering_failure,
            "if statement has no condition",
            statement.then_block ? statement.then_block->span : support::SourceSpan{},
            "IR lowering expects a semantically valid condition."
        );
        return;
    }

    const ValueId condition = lower_expression(*statement.condition, env);
    const BlockId preheader = current_block_;

    const BlockId then_block = start_block(next_block_name("if.then"));
    const BlockId else_block = start_block(next_block_name("if.else"));

    current_block_ = preheader;
    emit_conditional_branch(
        condition,
        then_block,
        else_block,
        statement.condition->span
    );

    current_block_ = then_block;
    Env then_env = env;

    if (statement.then_block) {
        lower_block(*statement.then_block, then_env, true);
    }

    const BlockId then_end = current_block_;

    current_block_ = else_block;
    Env else_env = env;

    if (statement.else_block) {
        lower_block(*statement.else_block, else_env, true);
    }

    const BlockId else_end = current_block_;

    if (then_end == invalid_block && else_end == invalid_block) {
        current_block_ = invalid_block;
        return;
    }

    const BlockId merge = start_block(next_block_name("if.end"));

    if (then_end != invalid_block) {
        current_block_ = then_end;
        emit_branch(merge, statement.condition->span);
    }

    if (else_end != invalid_block) {
        current_block_ = else_end;
        emit_branch(merge, statement.condition->span);
    }

    current_block_ = merge;

    if (then_end != invalid_block && else_end != invalid_block) {
        Env merged;

        for (const auto& [name, outer] : env) {
            const auto then_binding = then_env.find(name);
            const auto else_binding = else_env.find(name);

            if (then_binding == then_env.end() ||
                else_binding == else_env.end()) {
                merged[name] = outer;
                continue;
            }

            if (then_binding->second.slot != invalid_value &&
                then_binding->second.slot == else_binding->second.slot) {
                merged[name] = Binding{
                    invalid_value,
                    then_binding->second.slot,
                    then_binding->second.type
                };
                continue;
            }

            if (then_binding->second.value == else_binding->second.value &&
                then_binding->second.value != invalid_value) {
                merged[name] = then_binding->second;
                continue;
            }

            const Type value_type =
                function().value_type(then_binding->second.value);
            const ValueId phi = emit_phi(
                value_type,
                {
                    PhiIncoming{then_binding->second.value, then_end},
                    PhiIncoming{else_binding->second.value, else_end}
                },
                statement.condition->span
            );
            merged[name] =
                Binding{phi, invalid_value, then_binding->second.type};
        }

        env = std::move(merged);
    } else if (then_end != invalid_block) {
        Env merged;

        for (const auto& [name, outer] : env) {
            const auto updated = then_env.find(name);
            merged[name] =
                updated == then_env.end() ? outer : updated->second;
        }

        env = std::move(merged);
    } else {
        Env merged;

        for (const auto& [name, outer] : env) {
            const auto updated = else_env.find(name);
            merged[name] =
                updated == else_env.end() ? outer : updated->second;
        }

        env = std::move(merged);
    }
}

void Lowerer::lower_while(const ast::WhileStmt& statement, Env& env) {
    const BlockId preheader = current_block_;

    if (!statement.condition) {
        error(
            diagnostics::ir_codes::lowering_failure,
            "while statement has no condition",
            statement.body ? statement.body->span : support::SourceSpan{},
            "IR lowering expects a semantically valid condition."
        );
        return;
    }

    const BlockId header = start_block(next_block_name("while.header"));
    const BlockId body = start_block(next_block_name("while.body"));
    const BlockId exit = start_block(next_block_name("while.exit"));

    current_block_ = preheader;
    emit_branch(header, statement.condition->span);
    current_block_ = header;

    Env header_env = env;
    std::map<std::string, ValueId> phis;

    for (const auto& [name, binding] : env) {
        if (binding.slot != invalid_value) {
            continue;
        }

        const ValueId phi = emit_phi(
            function().value_type(binding.value),
            {PhiIncoming{binding.value, preheader}},
            statement.condition->span
        );
        header_env[name] = Binding{phi, invalid_value, binding.type};
        phis[name] = phi;
    }

    const ValueId condition = lower_expression(*statement.condition, header_env);
    emit_conditional_branch(
        condition,
        body,
        exit,
        statement.condition->span
    );

    current_block_ = body;
    Env body_env = header_env;

    if (statement.body) {
        lower_block(*statement.body, body_env, true);
    }

    const BlockId body_end = current_block_;

    if (body_end != invalid_block) {
        for (const auto& [name, phi] : phis) {
            const auto iterator = body_env.find(name);
            const ValueId incoming = iterator == body_env.end()
                ? phi
                : iterator->second.value;

            for (auto& instruction : function().blocks[header].instructions) {
                if (instruction.result == phi) {
                    instruction.incoming.push_back(
                        PhiIncoming{incoming, body_end}
                    );
                    break;
                }
            }
        }

        current_block_ = body_end;
        emit_branch(header, statement.condition->span);
    }

    current_block_ = exit;
    env = std::move(header_env);
}

ValueId Lowerer::lower_match(
    const ast::MatchExpr& expression,
    Env& env,
    Type result_type,
    support::SourceSpan span
) {
    if (!expression.scrutinee || expression.arms.empty() ||
        expression.scrutinee->type.kind != TypeKind::Enum) {
        error(
            diagnostics::ir_codes::lowering_failure,
            "match expression has no valid enum scrutinee or arms",
            span,
            "IR lowering expects a semantically validated enum match."
        );
        return invalid_value;
    }

    const ValueId scrutinee = lower_expression(*expression.scrutinee, env);
    if (scrutinee == invalid_value) {
        return invalid_value;
    }

    struct ArmResult {
        BlockId block = invalid_block;
        ValueId value = invalid_value;
    };
    std::vector<ArmResult> completed_arms;
    BlockId test_block = current_block_;

    for (const auto& arm : expression.arms) {
        if (!arm.pattern || !arm.body || test_block == invalid_block) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "match arm is incomplete",
                arm.span,
                "Every match arm must contain a pattern and body."
            );
            return invalid_value;
        }

        const BlockId arm_block = function().add_block(
            next_block_name("match.arm")
        );
        const bool catch_all_pattern =
            arm.pattern->kind == ast::Pattern::Kind::Wildcard ||
            arm.pattern->kind == ast::Pattern::Kind::Binding;
        const BlockId next_test = catch_all_pattern
            ? invalid_block
            : function().add_block(next_block_name("match.next"));
        Env arm_env = env;

        auto lower_pattern = [&](auto&& self,
                                 const ast::Pattern& pattern,
                                 ValueId value,
                                 BlockId success,
                                 BlockId failure) -> bool {
            if (pattern.kind == ast::Pattern::Kind::Wildcard) {
                emit_branch(success, pattern.span);
                return true;
            }

            if (pattern.kind == ast::Pattern::Kind::Binding) {
                arm_env[pattern.name] = Binding{
                    value, invalid_value, pattern.type
                };
                emit_branch(success, pattern.span);
                return true;
            }

            if (pattern.type.kind != TypeKind::Enum ||
                pattern.name != pattern.type.enum_name) {
                error(
                    diagnostics::ir_codes::lowering_failure,
                    "match pattern enum does not match its value",
                    pattern.span,
                    "A nested variant pattern must match the enum type of its payload."
                );
                return false;
            }

            const auto definition = std::find_if(
                module_.enums.begin(),
                module_.enums.end(),
                [&](const EnumDefinition& item) {
                    return item.name == pattern.type.enum_name;
                }
            );
            if (definition == module_.enums.end()) {
                error(
                    diagnostics::ir_codes::lowering_failure,
                    "match enum declaration was not found",
                    pattern.span,
                    "Every variant pattern must reference a declared enum."
                );
                return false;
            }

            const auto variant = std::find_if(
                definition->variants.begin(),
                definition->variants.end(),
                [&](const EnumVariant& item) {
                    return item.name == pattern.variant;
                }
            );
            if (variant == definition->variants.end()) {
                error(
                    diagnostics::ir_codes::lowering_failure,
                    "match variant '" + pattern.variant + "' was not found",
                    pattern.variant_span,
                    "Every variant pattern must reference a declared enum variant."
                );
                return false;
            }
            if (variant->payload_types.size() != pattern.subpatterns.size()) {
                error(
                    diagnostics::ir_codes::lowering_failure,
                    "match pattern payload arity does not match its variant",
                    pattern.span,
                    "A variant pattern must contain one subpattern per payload field."
                );
                return false;
            }

            const ValueId tag = create_value(types::make_type(TypeKind::U32));
            Instruction read_tag;
            read_tag.kind = InstructionKind::EnumTag;
            read_tag.type = types::make_type(TypeKind::U32);
            read_tag.result = tag;
            read_tag.operands.push_back(value);
            read_tag.span = pattern.span;
            emit(std::move(read_tag));

            const ValueId expected_tag = create_value(
                types::make_type(TypeKind::U32)
            );
            Instruction tag_constant;
            tag_constant.kind = InstructionKind::Constant;
            tag_constant.type = types::make_type(TypeKind::U32);
            tag_constant.result = expected_tag;
            tag_constant.literal.kind =
                LiteralValue::Kind::UnsignedInteger;
            tag_constant.literal.unsigned_integer = static_cast<std::uint64_t>(
                std::distance(definition->variants.begin(), variant)
            );
            tag_constant.span = pattern.span;
            emit(std::move(tag_constant));

            const ValueId condition = emit_binary(
                lexer::TokenType::EqualEqual,
                tag,
                expected_tag,
                types::make_type(TypeKind::Bool),
                pattern.span
            );
            const BlockId payload_block = function().add_block(
                next_block_name("match.payload")
            );
            emit_conditional_branch(
                condition, payload_block, failure, pattern.span
            );
            current_block_ = payload_block;

            if (pattern.subpatterns.empty()) {
                emit_branch(success, pattern.span);
                return true;
            }

            for (std::size_t index = 0;
                 index < pattern.subpatterns.size();
                 ++index) {
                if (!pattern.subpatterns[index]) {
                    error(
                        diagnostics::ir_codes::lowering_failure,
                        "match pattern contains an empty subpattern",
                        pattern.span,
                        "Every payload position must contain a valid pattern."
                    );
                    return false;
                }

                const ast::Pattern& subpattern = *pattern.subpatterns[index];
                const BlockId continuation = index + 1 == pattern.subpatterns.size()
                    ? success
                    : function().add_block(next_block_name("match.payload.next"));

                if (subpattern.kind == ast::Pattern::Kind::Wildcard) {
                    emit_branch(continuation, subpattern.span);
                } else {
                    const ValueId payload = create_value(subpattern.type);
                    Instruction extract;
                    extract.kind = InstructionKind::EnumPayload;
                    extract.type = subpattern.type;
                    extract.result = payload;
                    extract.operands.push_back(value);
                    extract.symbol = pattern.variant;
                    extract.literal.kind =
                        LiteralValue::Kind::UnsignedInteger;
                    extract.literal.unsigned_integer = index;
                    extract.span = subpattern.span;
                    emit(std::move(extract));

                    if (!self(self, subpattern, payload, continuation, failure)) {
                        return false;
                    }
                }
                current_block_ = continuation;
            }
            return true;
        };

        current_block_ = test_block;
        if (!lower_pattern(
                lower_pattern,
                *arm.pattern,
                scrutinee,
                arm_block,
                next_test
            )) {
            return invalid_value;
        }

        current_block_ = arm_block;
        const ValueId arm_value = lower_expression(*arm.body, arm_env);
        if (arm.body->type.kind != TypeKind::Unit &&
            arm_value == invalid_value) {
            return invalid_value;
        }
        if (current_block_ != invalid_block) {
            completed_arms.push_back(ArmResult{current_block_, arm_value});
        }
        current_block_ = invalid_block;
        test_block = next_test;
        if (catch_all_pattern) {
            break;
        }
    }

    if (test_block != invalid_block) {
        current_block_ = test_block;
        terminate(Terminator{
            TerminatorKind::Unreachable,
            invalid_value,
            invalid_block,
            invalid_block,
            invalid_value,
            span,
            {}
        });
    }

    if (completed_arms.empty()) {
        current_block_ = invalid_block;
        return invalid_value;
    }

    const BlockId merge = function().add_block(next_block_name("match.end"));
    std::vector<PhiIncoming> incoming;
    incoming.reserve(completed_arms.size());
    for (const auto& arm : completed_arms) {
        current_block_ = arm.block;
        emit_branch(merge, span);
        if (result_type.kind != TypeKind::Unit) {
            incoming.push_back(PhiIncoming{arm.value, arm.block});
        }
    }

    current_block_ = merge;
    if (result_type.kind == TypeKind::Unit) {
        return invalid_value;
    }
    if (incoming.size() == 1) {
        return incoming.front().value;
    }
    return emit_phi(result_type, std::move(incoming), span);
}

ValueId Lowerer::lower_expression(const ast::Expr& expression, Env& env) {
    if (const auto* cast = std::get_if<ast::CastExpr>(&expression.node)) {
        if (!cast->operand) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "numeric cast has no operand",
                expression.span,
                "Semantic analysis must provide a valid numeric cast operand."
            );
            return invalid_value;
        }

        if (expression.constant.has_value()) {
            return emit_constant(expression, expression.constant);
        }

        const ValueId operand = lower_expression(*cast->operand, env);
        if (operand == invalid_value) {
            return invalid_value;
        }

        const ValueId value = create_value(expression.type);
        Instruction instruction;
        instruction.kind = InstructionKind::NumericCast;
        instruction.type = expression.type;
        instruction.result = value;
        instruction.operands.push_back(operand);
        instruction.span = expression.span;
        emit(std::move(instruction));
        return value;
    }

    if (const auto* unary = std::get_if<ast::UnaryExpr>(&expression.node)) {
        if (unary->operand && is_literal_expression(*unary->operand) &&
            expression.constant.has_value()) {
            return emit_constant(expression, expression.constant);
        }
    }

    if (is_literal_expression(expression)) {
        if (!expression.constant.has_value()) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "literal expression has no typed constant",
                expression.span,
                "IR lowering expects the type checker to assign a constant "
                "value to every literal."
            );
            return invalid_value;
        }

        if (types::is_reference(expression.type.kind)) {
            const ValueId operand = create_value(types::make_type(TypeKind::Str));
            Instruction constant;
            constant.kind = InstructionKind::Constant;
            constant.type = types::make_type(TypeKind::Str);
            constant.result = operand;
            constant.literal = to_ir_literal(expression.constant);
            constant.span = expression.span;
            emit(std::move(constant));

            const ValueId value = create_value(expression.type);
            Instruction borrow;
            borrow.kind = InstructionKind::Unary;
            borrow.type = expression.type;
            borrow.result = value;
            borrow.op = Operator::Borrow;
            borrow.operands.push_back(operand);
            borrow.span = expression.span;
            emit(std::move(borrow));
            return value;
        }

        return emit_constant(expression, expression.constant);
    }

    if (const auto* borrow_expression = std::get_if<ast::BorrowExpr>(
            &expression.node)) {
        const auto local = env.find(borrow_expression->name);

        if (local != env.end()) {
            if (borrow_expression->mutable_) {
                return materialize_binding(local->second, expression.span);
            }

            const ValueId operand = read_binding(
                local->second,
                expression.span
            );
            const ValueId value = create_value(expression.type);
            Instruction instruction;
            instruction.kind = InstructionKind::Unary;
            instruction.type = expression.type;
            instruction.result = value;
            instruction.op = Operator::Borrow;
            instruction.operands.push_back(operand);
            instruction.span = expression.span;
            emit(std::move(instruction));
            return value;
        }

        if (globals_.find(borrow_expression->name) != globals_.end()) {
            const ValueId operand = create_value(types::make_type(TypeKind::Str));
            Instruction load;
            load.kind = InstructionKind::LoadGlobal;
            load.type = types::make_type(TypeKind::Str);
            load.result = operand;
            load.symbol = borrow_expression->name;
            load.span = expression.span;
            emit(std::move(load));

            const ValueId value = create_value(expression.type);
            Instruction instruction;
            instruction.kind = InstructionKind::Unary;
            instruction.type = expression.type;
            instruction.result = value;
            instruction.op = Operator::Borrow;
            instruction.operands.push_back(operand);
            instruction.span = expression.span;
            emit(std::move(instruction));
            return value;
        }

        error(
            diagnostics::ir_codes::lowering_failure,
            "borrowed variable '" + borrow_expression->name +
                "' was not resolved",
            expression.span,
            "IR lowering expects semantic analysis to resolve every name."
        );
        return invalid_value;
    }

    if (const auto* move_expression = std::get_if<ast::MoveExpr>(
            &expression.node)) {
        const auto local = env.find(move_expression->name);

        if (local != env.end()) {
            if (local->second.type.kind == TypeKind::StrMutRef) {
                return local->second.value;
            }

            return read_binding(local->second, expression.span);
        }

        error(
            diagnostics::ir_codes::lowering_failure,
            "moved variable '" + move_expression->name +
                "' was not resolved",
            expression.span,
            "IR lowering expects semantic analysis to validate ownership."
        );
        return invalid_value;
    }

    if (const auto* identifier = std::get_if<ast::IdentifierExpr>(&expression.node)) {
        const auto local = env.find(identifier->name);

        if (local != env.end()) {
            if (local->second.type.kind == TypeKind::StrMutRef) {
                return local->second.value;
            }

            return read_binding(local->second, expression.span);
        }

        if (globals_.find(identifier->name) == globals_.end()) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "identifier '" + identifier->name + "' was not resolved",
                expression.span,
                "IR lowering expects semantic analysis to resolve every name."
            );
            return invalid_value;
        }

        const ValueId value = create_value(expression.type);
        Instruction load;
        load.kind = InstructionKind::LoadGlobal;
        load.type = expression.type;
        load.result = value;
        load.symbol = identifier->name;
        load.span = expression.span;
        emit(std::move(load));
        return value;
    }

    if (const auto* unary = std::get_if<ast::UnaryExpr>(&expression.node)) {
        if (!unary->operand) {
            return invalid_value;
        }

        const ValueId operand = lower_expression(*unary->operand, env);

        if (operand == invalid_value) {
            return invalid_value;
        }

        const ValueId value = create_value(expression.type);
        Instruction instruction;
        instruction.kind = InstructionKind::Unary;
        instruction.type = expression.type;
        instruction.result = value;
        instruction.op = to_ir_operator(unary->op);
        instruction.operands.push_back(operand);
        instruction.span = expression.span;
        emit(std::move(instruction));
        return value;
    }

    if (const auto* binary = std::get_if<ast::BinaryExpr>(&expression.node)) {
        if (!binary->left || !binary->right) {
            return invalid_value;
        }

        if (binary->op == lexer::TokenType::AndAnd) {
            return lower_logical(*binary, env, true);
        }

        if (binary->op == lexer::TokenType::OrOr) {
            return lower_logical(*binary, env, false);
        }

        const ValueId left = lower_expression(*binary->left, env);
        const ValueId right = lower_expression(*binary->right, env);

        if (left == invalid_value || right == invalid_value) {
            return invalid_value;
        }

        return emit_binary(
            binary->op,
            left,
            right,
            expression.type,
            expression.span
        );
    }

    if (const auto* tuple = std::get_if<ast::TupleLiteralExpr>(
            &expression.node)) {
        std::vector<ValueId> elements;
        elements.reserve(tuple->elements.size());

        for (const auto& element : tuple->elements) {
            const ValueId value = lower_expression(*element, env);

            if (value == invalid_value) {
                return invalid_value;
            }

            elements.push_back(value);
        }

        const ValueId value = create_value(expression.type);
        Instruction instruction;
        instruction.kind = InstructionKind::Tuple;
        instruction.type = expression.type;
        instruction.result = value;
        instruction.operands = std::move(elements);
        instruction.span = expression.span;
        emit(std::move(instruction));
        return value;
    }

    if (const auto* access = std::get_if<ast::TupleAccessExpr>(
            &expression.node)) {
        if (!access->base) {
            return invalid_value;
        }

        const ValueId base = lower_expression(*access->base, env);

        if (base == invalid_value) {
            return invalid_value;
        }

        const ValueId value = create_value(expression.type);
        Instruction instruction;
        instruction.kind = InstructionKind::Extract;
        instruction.type = expression.type;
        instruction.result = value;
        instruction.literal.kind = LiteralValue::Kind::UnsignedInteger;
        instruction.literal.unsigned_integer = access->index;
        instruction.operands.push_back(base);
        instruction.span = expression.span;
        emit(std::move(instruction));
        return value;
    }

    if (const auto* array = std::get_if<ast::ArrayLiteralExpr>(
            &expression.node)) {
        std::vector<ValueId> elements;
        elements.reserve(array->elements.size());

        for (const auto& element : array->elements) {
            const ValueId value = lower_expression(*element, env);

            if (value == invalid_value) {
                return invalid_value;
            }

            elements.push_back(value);
        }

        const ValueId value = create_value(expression.type);
        Instruction instruction;
        instruction.kind = InstructionKind::Array;
        instruction.type = expression.type;
        instruction.result = value;
        instruction.operands = std::move(elements);
        instruction.span = expression.span;
        emit(std::move(instruction));
        return value;
    }

    if (const auto* access = std::get_if<ast::ArrayAccessExpr>(
            &expression.node)) {
        if (!access->base || !access->index) {
            return invalid_value;
        }

        const ValueId base = lower_expression(*access->base, env);

        if (base == invalid_value) {
            return invalid_value;
        }

        const ValueId index = lower_expression(*access->index, env);

        if (index == invalid_value) {
            return invalid_value;
        }

        const ValueId value = create_value(expression.type);
        Instruction instruction;
        instruction.kind = InstructionKind::ArrayGet;
        instruction.type = expression.type;
        instruction.result = value;
        instruction.operands = {base, index};
        instruction.span = expression.span;
        emit(std::move(instruction));
        return value;
    }

    if (const auto* literal = std::get_if<ast::StructLiteralExpr>(
            &expression.node)) {
        const Type& struct_type = expression.type;

        if (struct_type.kind != TypeKind::Struct ||
            struct_type.elements.size() != struct_type.field_names.size()) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "struct literal has no resolved struct type",
                expression.span,
                "IR lowering expects the type checker to resolve struct "
                "fields."
            );
            return invalid_value;
        }

        std::vector<ValueId> fields(
            struct_type.elements.size(),
            invalid_value
        );

        for (const auto& field : literal->fields) {
            if (!field.value) {
                continue;
            }

            const auto position = std::find(
                struct_type.field_names.begin(),
                struct_type.field_names.end(),
                field.name
            );

            if (position == struct_type.field_names.end()) {
                error(
                    diagnostics::ir_codes::lowering_failure,
                    "struct field '" + field.name + "' was not resolved",
                    field.name_span,
                    "IR lowering expects semantic analysis to resolve every "
                    "struct field."
                );
                return invalid_value;
            }

            const std::size_t index = static_cast<std::size_t>(
                std::distance(struct_type.field_names.begin(), position)
            );
            const ValueId value = lower_expression(*field.value, env);

            if (value == invalid_value) {
                return invalid_value;
            }

            fields[index] = value;
        }

        if (std::find(fields.begin(), fields.end(), invalid_value) !=
            fields.end()) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "struct literal is missing a field value",
                expression.span,
                "IR lowering expects all struct fields to be initialized."
            );
            return invalid_value;
        }

        const ValueId value = create_value(expression.type);
        Instruction instruction;
        instruction.kind = InstructionKind::Struct;
        instruction.type = expression.type;
        instruction.result = value;
        instruction.operands = std::move(fields);
        instruction.span = expression.span;
        emit(std::move(instruction));
        return value;
    }

    if (const auto* variant = std::get_if<ast::EnumVariantExpr>(
            &expression.node)) {
        if (expression.type.kind != TypeKind::Enum ||
            expression.type.enum_name != variant->enum_name) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "enum variant has no resolved enum type",
                expression.span,
                "IR lowering expects semantic analysis to resolve the enum type."
            );
            return invalid_value;
        }

        const auto definition = std::find_if(
            module_.enums.begin(),
            module_.enums.end(),
            [&](const EnumDefinition& item) {
                return item.name == variant->enum_name;
            }
        );
        if (definition == module_.enums.end()) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "enum declaration '" + variant->enum_name + "' was not found",
                variant->enum_span,
                "Every enum construction must reference a module declaration."
            );
            return invalid_value;
        }

        const auto selected = std::find_if(
            definition->variants.begin(),
            definition->variants.end(),
            [&](const EnumVariant& item) {
                return item.name == variant->variant;
            }
        );
        if (selected == definition->variants.end()) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "enum variant '" + variant->variant + "' was not found",
                variant->variant_span,
                "Every enum construction must reference a declared variant."
            );
            return invalid_value;
        }

        const std::size_t tag = static_cast<std::size_t>(
            std::distance(definition->variants.begin(), selected)
        );
        if (selected->payload_types.size() != variant->arguments.size()) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "enum variant payload arity does not match its declaration",
                expression.span,
                "The number of constructed payload values must match the variant signature."
            );
            return invalid_value;
        }

        std::vector<ValueId> payload;
        payload.reserve(variant->arguments.size());
        for (std::size_t index = 0; index < variant->arguments.size(); ++index) {
            if (!variant->arguments[index]) {
                return invalid_value;
            }
            const ValueId value = lower_expression(*variant->arguments[index], env);
            if (value == invalid_value) {
                return invalid_value;
            }
            if (function().value_type(value) != selected->payload_types[index]) {
                error(
                    diagnostics::ir_codes::lowering_failure,
                    "enum variant payload type does not match its declaration",
                    variant->arguments[index]->span,
                    "Each payload operand must have the declared variant payload type."
                );
                return invalid_value;
            }
            payload.push_back(value);
        }

        const ValueId value = create_value(expression.type);
        Instruction instruction;
        instruction.kind = InstructionKind::EnumConstruct;
        instruction.type = expression.type;
        instruction.result = value;
        instruction.symbol = variant->variant;
        instruction.literal.kind = LiteralValue::Kind::UnsignedInteger;
        instruction.literal.unsigned_integer = tag;
        instruction.operands = std::move(payload);
        instruction.span = expression.span;
        emit(std::move(instruction));
        return value;
    }

    if (const auto* access = std::get_if<ast::FieldAccessExpr>(
            &expression.node)) {
        if (!access->base) {
            return invalid_value;
        }

        const ValueId base = lower_expression(*access->base, env);

        if (base == invalid_value) {
            return invalid_value;
        }

        const Type& base_type = access->base->type;

        if (base_type.kind != TypeKind::Struct ||
            base_type.elements.size() != base_type.field_names.size()) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "field access has no resolved struct base",
                expression.span,
                "IR lowering expects semantic analysis to resolve every "
                "field access."
            );
            return invalid_value;
        }

        const auto position = std::find(
            base_type.field_names.begin(),
            base_type.field_names.end(),
            access->field
        );

        if (position == base_type.field_names.end()) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "struct field '" + access->field + "' was not resolved",
                access->field_span,
                "IR lowering expects semantic analysis to resolve every "
                "struct field."
            );
            return invalid_value;
        }

        const std::size_t index = static_cast<std::size_t>(
            std::distance(base_type.field_names.begin(), position)
        );
        const ValueId value = create_value(expression.type);
        Instruction instruction;
        instruction.kind = InstructionKind::Field;
        instruction.type = expression.type;
        instruction.result = value;
        instruction.literal.kind = LiteralValue::Kind::UnsignedInteger;
        instruction.literal.unsigned_integer = index;
        instruction.operands.push_back(base);
        instruction.span = expression.span;
        emit(std::move(instruction));
        return value;
    }

    if (const auto* match = std::get_if<ast::MatchExpr>(&expression.node)) {
        return lower_match(*match, env, expression.type, expression.span);
    }

    if (const auto* call = std::get_if<ast::CallExpr>(&expression.node)) {
        std::vector<ValueId> arguments;
        arguments.reserve(call->arguments.size());

        for (const auto& argument : call->arguments) {
            const ValueId value = lower_expression(*argument, env);

            if (value == invalid_value) {
                return invalid_value;
            }

            arguments.push_back(value);
        }

        const bool output_builtin =
            call->callee == "print" || call->callee == "println" ||
            call->callee == "print_i32";

        if (!output_builtin &&
            functions_.find(call->callee) == functions_.end()) {
            error(
                diagnostics::ir_codes::lowering_failure,
                "call target '" + call->callee + "' was not resolved",
                call->callee_span,
                "IR lowering expects semantic analysis to resolve every call."
            );
            return invalid_value;
        }

        ValueId value = invalid_value;

        if (expression.type.kind != TypeKind::Unit) {
            value = create_value(expression.type);
        }

        Instruction instruction;
        instruction.kind = InstructionKind::Call;
        instruction.type = expression.type;
        instruction.result = value;
        instruction.operands = std::move(arguments);
        instruction.symbol = call->callee;
        instruction.span = expression.span;
        emit(std::move(instruction));
        return value;
    }

    error(
        diagnostics::ir_codes::unsupported_construct,
        "unsupported expression during IR lowering",
        expression.span,
        "The expression kind is not part of the implemented SAO-IR lowering."
    );
    return invalid_value;
}

ValueId Lowerer::lower_logical(
    const ast::BinaryExpr& binary,
    Env& env,
    bool is_and
) {
    const ValueId left = lower_expression(*binary.left, env);

    if (left == invalid_value) {
        return invalid_value;
    }

    const BlockId preheader = current_block_;
    const BlockId rhs_block = start_block(next_block_name("logic.rhs"));
    const BlockId short_block = start_block(next_block_name("logic.short"));
    const BlockId merge = start_block(next_block_name("logic.end"));

    current_block_ = preheader;

    if (is_and) {
        emit_conditional_branch(left, rhs_block, short_block, binary.left->span);
    } else {
        emit_conditional_branch(left, short_block, rhs_block, binary.left->span);
    }

    current_block_ = short_block;
    const ValueId short_value = emit_bool_constant(!is_and, binary.left->span);
    emit_branch(merge, binary.left->span);

    current_block_ = rhs_block;
    const ValueId right = lower_expression(*binary.right, env);
    const BlockId rhs_end = current_block_;
    emit_branch(merge, binary.right->span);

    current_block_ = merge;
    return emit_phi(
        types::make_type(TypeKind::Bool),
        {
            PhiIncoming{right, rhs_end},
            PhiIncoming{short_value, short_block}
        },
        binary.left->span
    );
}

ValueId Lowerer::emit_bool_constant(bool value, support::SourceSpan span) {
    const ValueId result = create_value(types::make_type(TypeKind::Bool));

    Instruction instruction;
    instruction.kind = InstructionKind::Constant;
    instruction.type = types::make_type(TypeKind::Bool);
    instruction.result = result;
    instruction.literal.kind = LiteralValue::Kind::Bool;
    instruction.literal.boolean = value;
    instruction.span = span;
    emit(std::move(instruction));
    return result;
}

ValueId Lowerer::emit_constant(
    const ast::Expr& expression,
    const ast::LiteralValue& literal
) {
    const ValueId value = create_value(expression.type);

    Instruction instruction;
    instruction.kind = InstructionKind::Constant;
    instruction.type = expression.type;
    instruction.result = value;
    instruction.literal = literal.kind == ast::LiteralValue::Kind::None
        ? zero_literal(expression.type.kind)
        : to_ir_literal(literal);
    instruction.span = expression.span;
    emit(std::move(instruction));
    return value;
}

ValueId Lowerer::emit_binary(
    lexer::TokenType op,
    ValueId left,
    ValueId right,
    Type type,
    support::SourceSpan span
) {
    const ValueId value = create_value(type);

    Instruction instruction;
    instruction.kind = InstructionKind::Binary;
    instruction.type = type;
    instruction.result = value;
    instruction.op = to_ir_operator(op);
    instruction.operands = {left, right};
    instruction.span = span;
    emit(std::move(instruction));
    return value;
}

ValueId Lowerer::emit_phi(
    Type type,
    std::vector<PhiIncoming> incoming,
    support::SourceSpan span
) {
    const ValueId value = create_value(type);

    Instruction instruction;
    instruction.kind = InstructionKind::Phi;
    instruction.type = type;
    instruction.result = value;
    instruction.incoming = std::move(incoming);
    instruction.span = span;
    emit(std::move(instruction));
    return value;
}

void Lowerer::emit_branch(BlockId target, support::SourceSpan span) {
    Terminator terminator;
    terminator.kind = TerminatorKind::Branch;
    terminator.target = target;
    terminator.span = span;
    terminate(std::move(terminator));
}

void Lowerer::emit_conditional_branch(
    ValueId condition,
    BlockId true_target,
    BlockId false_target,
    support::SourceSpan span
) {
    Terminator terminator;
    terminator.kind = TerminatorKind::ConditionalBranch;
    terminator.condition = condition;
    terminator.target = true_target;
    terminator.false_target = false_target;
    terminator.span = span;
    terminate(std::move(terminator));
}

void Lowerer::emit_return(ValueId value, support::SourceSpan span) {
    Terminator terminator;
    terminator.kind = TerminatorKind::Return;
    terminator.value = value;
    terminator.span = span;
    terminate(std::move(terminator));
}

void Lowerer::emit_contract_check(
    ValueId condition,
    std::string message,
    support::SourceSpan span
) {
    if (condition == invalid_value) {
        return;
    }

    const BlockId ok_block = function().add_block(
        next_block_name("contract.ok")
    );

    Terminator terminator;
    terminator.kind = TerminatorKind::ConditionalTrap;
    terminator.condition = condition;
    terminator.target = ok_block;
    terminator.symbol = std::move(message);
    terminator.span = span;
    terminate(std::move(terminator));
    current_block_ = ok_block;
}

void Lowerer::lower_checked_return(
    ValueId value,
    Env& env,
    support::SourceSpan span
) {
    if (current_declaration_ == nullptr) {
        emit_return(value, span);
        return;
    }

    Env result_env = env;

    if (value != invalid_value) {
        result_env["result"] = Binding{
            value,
            invalid_value,
            current_declaration_->return_type
        };
    }

    for (const auto& contract : current_declaration_->contracts) {
        if (contract.kind != ast::ContractKind::Ensures ||
            !contract.condition ||
            current_block_ == invalid_block) {
            continue;
        }

        const ValueId condition = lower_expression(
            *contract.condition,
            result_env
        );
        emit_contract_check(condition, "postcondition", contract.span);
    }

    emit_return(value, span);
}

ValueId Lowerer::read_binding(
    const Binding& binding,
    support::SourceSpan span
) {
    if (binding.slot != invalid_value) {
        return emit_load_local(binding.slot, binding.type, span);
    }

    return binding.value;
}

ValueId Lowerer::materialize_binding(
    Binding& binding,
    support::SourceSpan span
) {
    if (binding.slot != invalid_value) {
        return binding.slot;
    }

    binding.slot = create_value(types::make_type(TypeKind::StrMutRef));
    Instruction alloca;
    alloca.kind = InstructionKind::Alloca;
    alloca.type = types::make_type(TypeKind::StrMutRef);
    alloca.result = binding.slot;
    alloca.span = span;
    emit(std::move(alloca));
    emit_store_local(binding.slot, binding.value, span);
    return binding.slot;
}

ValueId Lowerer::emit_load_local(
    ValueId slot,
    Type type,
    support::SourceSpan span
) {
    const ValueId value = create_value(type);
    Instruction load;
    load.kind = InstructionKind::LoadLocal;
    load.type = type;
    load.result = value;
    load.operands.push_back(slot);
    load.span = span;
    emit(std::move(load));
    return value;
}

void Lowerer::emit_store_local(
    ValueId slot,
    ValueId value,
    support::SourceSpan span
) {
    Instruction store;
    store.kind = InstructionKind::StoreLocal;
    store.type = types::make_type(TypeKind::Str);
    store.operands = {slot, value};
    store.span = span;
    emit(std::move(store));
}

void Lowerer::collect_mutable_borrow_names(const ast::Block& block) {
    for (const auto& statement : block.statements) {
        if (statement) {
            collect_mutable_borrow_names(*statement);
        }
    }
}

void Lowerer::collect_mutable_borrow_names(const ast::Stmt& statement) {
    if (const auto* declaration = std::get_if<ast::LetStmt>(&statement.node)) {
        if (declaration->initializer) {
            collect_mutable_borrow_names(*declaration->initializer);
        }
        return;
    }

    if (const auto* assignment = std::get_if<ast::AssignStmt>(&statement.node)) {
        if (assignment->value) {
            collect_mutable_borrow_names(*assignment->value);
        }
        return;
    }

    if (const auto* return_statement =
            std::get_if<ast::ReturnStmt>(&statement.node)) {
        if (return_statement->value) {
            collect_mutable_borrow_names(*return_statement->value);
        }
        return;
    }

    if (const auto* if_statement = std::get_if<ast::IfStmt>(&statement.node)) {
        if (if_statement->condition) {
            collect_mutable_borrow_names(*if_statement->condition);
        }

        if (if_statement->then_block) {
            collect_mutable_borrow_names(*if_statement->then_block);
        }

        if (if_statement->else_block) {
            collect_mutable_borrow_names(*if_statement->else_block);
        }
        return;
    }

    if (const auto* while_statement = std::get_if<ast::WhileStmt>(
            &statement.node)) {
        if (while_statement->condition) {
            collect_mutable_borrow_names(*while_statement->condition);
        }

        if (while_statement->body) {
            collect_mutable_borrow_names(*while_statement->body);
        }
        return;
    }

    if (const auto* expression_statement = std::get_if<ast::ExprStmt>(
            &statement.node)) {
        if (expression_statement->expression) {
            collect_mutable_borrow_names(*expression_statement->expression);
        }
        return;
    }

    if (const auto* block_statement = std::get_if<ast::BlockStmt>(
            &statement.node)) {
        if (block_statement->block) {
            collect_mutable_borrow_names(*block_statement->block);
        }
    }
}

void Lowerer::collect_mutable_borrow_names(const ast::Expr& expression) {
    if (const auto* borrow = std::get_if<ast::BorrowExpr>(&expression.node)) {
        if (borrow->mutable_) {
            mutable_borrow_names_.insert(borrow->name);
        }
        return;
    }

    if (const auto* unary = std::get_if<ast::UnaryExpr>(&expression.node)) {
        if (unary->operand) {
            collect_mutable_borrow_names(*unary->operand);
        }
        return;
    }

    if (const auto* binary = std::get_if<ast::BinaryExpr>(&expression.node)) {
        if (binary->left) {
            collect_mutable_borrow_names(*binary->left);
        }

        if (binary->right) {
            collect_mutable_borrow_names(*binary->right);
        }
        return;
    }

    if (const auto* call = std::get_if<ast::CallExpr>(&expression.node)) {
        for (const auto& argument : call->arguments) {
            if (argument) {
                collect_mutable_borrow_names(*argument);
            }
        }
    }
}

std::string Lowerer::next_block_name(std::string_view prefix) {
    return std::string(prefix) + "." +
           std::to_string(function().blocks.size());
}

std::string Lowerer::unique_global_initializer_name() const {
    std::string name = "__saofara_init_globals";
    std::size_t suffix = 0;

    while (functions_.find(name) != functions_.end() ||
           module_.find_function(name) != nullptr) {
        ++suffix;
        name = "__saofara_init_globals_" + std::to_string(suffix);
    }

    return name;
}

void Lowerer::error(
    std::string_view code,
    std::string_view message,
    support::SourceSpan span,
    std::string_view explanation
) {
    diagnostics_.push_back(diagnostics::make_diagnostic(
        code,
        diagnostics::Severity::Error,
        diagnostics::Phase::CodeGeneration,
        message,
        module_.source_name,
        span,
        explanation
    ));
}

} // namespace saofara::ir
