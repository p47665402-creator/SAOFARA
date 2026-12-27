#ifndef SAOFARA_IR_OPTIMIZER_HPP
#define SAOFARA_IR_OPTIMIZER_HPP

#include "saofara/ir/ir.hpp"

#include <cstddef>

namespace saofara::ir {

struct OptimizationOptions {
    bool constant_folding = true;
    bool copy_propagation = true;
    bool common_subexpression_elimination = true;
    bool cfg_simplification = true;
    bool dead_block_elimination = true;
    bool dead_code_elimination = true;
    std::size_t max_iterations = 32;
};

struct OptimizationResult {
    Module module;
    bool changed = false;
};

[[nodiscard]] OptimizationResult optimize_module(
    Module module,
    const OptimizationOptions& options = {}
);

} // namespace saofara::ir

#endif // SAOFARA_IR_OPTIMIZER_HPP
