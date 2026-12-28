#include "source_pipeline.hpp"

#include "saofara/backend/llvm_backend.hpp"
#include "saofara/ir/optimizer.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
    std::optional<saofara::ir::Module> module =
        saofara::tests::fuzz::lower_source(data, size);

    if (!module) {
        return 0;
    }

    saofara::ir::OptimizationOptions options;
    options.max_iterations = 4;
    saofara::ir::OptimizationResult optimized =
        saofara::ir::optimize_module(std::move(*module), options);

    if (!optimized.ok) {
        return 0;
    }

    (void)saofara::backend::emit_llvm(optimized.module);
    return 0;
}
