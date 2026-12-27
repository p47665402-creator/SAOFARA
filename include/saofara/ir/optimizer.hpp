#ifndef SAOFARA_IR_OPTIMIZER_HPP
#define SAOFARA_IR_OPTIMIZER_HPP

#include "saofara/ir/ir.hpp"

#include <cstddef>

namespace saofara::ir {

struct OptimizationOptions {
    bool constant_folding = true;
    bool dead_code_elimination = true;
    std::size_t max_iterations = 8;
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
