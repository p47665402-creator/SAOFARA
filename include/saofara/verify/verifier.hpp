#ifndef SAOFARA_VERIFY_VERIFIER_HPP
#define SAOFARA_VERIFY_VERIFIER_HPP

#include "saofara/ast/ast.hpp"
#include "saofara/diagnostics/diagnostic.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace saofara::verify {

enum class ContractStatus {
    Proved,
    RuntimeChecked,
    Violated
};

[[nodiscard]] constexpr std::string_view
contract_status_name(ContractStatus status) noexcept {
    switch (status) {
        case ContractStatus::Proved: return "proved";
        case ContractStatus::RuntimeChecked: return "runtime-checked";
        case ContractStatus::Violated: return "violated";
    }

    return "unknown";
}

struct ContractReport {
    std::string function_name;
    ast::ContractKind kind = ast::ContractKind::Requires;
    ContractStatus status = ContractStatus::RuntimeChecked;
    support::SourceSpan span{};
};

struct VerificationResult {
    bool ok = true;
    std::vector<ContractReport> contracts;
    std::vector<diagnostics::Diagnostic> diagnostics;
};

[[nodiscard]] VerificationResult verify_program(const ast::Program& program);

} // namespace saofara::verify

#endif // SAOFARA_VERIFY_VERIFIER_HPP
