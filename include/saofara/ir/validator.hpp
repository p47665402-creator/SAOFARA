#ifndef SAOFARA_IR_VALIDATOR_HPP
#define SAOFARA_IR_VALIDATOR_HPP

#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/ir/ir.hpp"

#include <vector>

namespace saofara::ir {

struct ValidationResult {
    bool ok = false;
    std::vector<diagnostics::Diagnostic> diagnostics;
};

[[nodiscard]] ValidationResult validate_module(const Module& module);

} // namespace saofara::ir

#endif // SAOFARA_IR_VALIDATOR_HPP
