#include "saofara/verify/verifier.hpp"

namespace saofara::verify {

namespace {

[[nodiscard]] bool is_constant_bool(
    const ast::Expr& expression,
    bool& value
) {
    if (!expression.constant.has_value() ||
        expression.constant.kind != ast::LiteralValue::Kind::Bool) {
        return false;
    }

    value = expression.constant.boolean;
    return true;
}

[[nodiscard]] std::string contract_label(ast::ContractKind kind) {
    return kind == ast::ContractKind::Requires
        ? "precondition"
        : "postcondition";
}

} // namespace

VerificationResult verify_program(const ast::Program& program) {
    VerificationResult result;

    for (const auto& function : program.functions) {
        for (const auto& contract : function.contracts) {
            ContractReport report;
            report.function_name = function.name;
            report.kind = contract.kind;
            report.span = contract.span;

            bool value = false;

            if (contract.condition &&
                is_constant_bool(*contract.condition, value)) {
                if (value) {
                    report.status = ContractStatus::Proved;
                } else {
                    report.status = ContractStatus::Violated;
                    result.ok = false;
                    result.diagnostics.push_back(diagnostics::make_diagnostic(
                        diagnostics::verification_codes::contract_violation,
                        diagnostics::Severity::Error,
                        diagnostics::Phase::Verification,
                        contract_label(contract.kind) +
                            " is false for every execution",
                        program.source_name,
                        contract.span,
                        "A contract that constant-folds to false can never be "
                        "satisfied. Remove it or correct the condition."
                    ));
                }
            } else {
                report.status = ContractStatus::RuntimeChecked;
            }

            result.contracts.push_back(std::move(report));
        }
    }

    return result;
}

} // namespace saofara::verify
