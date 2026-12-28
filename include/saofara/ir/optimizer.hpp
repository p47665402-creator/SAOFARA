#ifndef SAOFARA_IR_OPTIMIZER_HPP
#define SAOFARA_IR_OPTIMIZER_HPP

#include "saofara/ir/ir.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/support/limits.hpp"

#include <cstddef>
#include <vector>

namespace saofara::ir {

struct OptimizationOptions {
    bool constant_folding = true;
    bool copy_propagation = true;
    bool common_subexpression_elimination = true;
    bool cfg_simplification = true;
    bool dead_block_elimination = true;
    bool dead_code_elimination = true;
    std::size_t max_iterations =
        support::ResourceLimits{}.max_optimizer_iterations;
    support::ResourceLimits limits{};
};

struct OptimizationResult {
    Module module;
    bool changed = false;
    bool ok = true;
    std::vector<diagnostics::Diagnostic> diagnostics;
};

[[nodiscard]] OptimizationResult optimize_module(
    Module module,
    const OptimizationOptions& options = {}
);

} // namespace saofara::ir

#endif // SAOFARA_IR_OPTIMIZER_HPP
