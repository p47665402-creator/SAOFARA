#include "ir_fuzz_support.hpp"
#include "source_pipeline.hpp"

#include "saofara/ir/optimizer.hpp"
#include "saofara/ir/validator.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
    saofara::ir::OptimizationOptions options;
    options.max_iterations = 4;

    saofara::ir::Module generated =
        saofara::tests::fuzz::make_ir(data, size);
    (void)saofara::ir::optimize_module(std::move(generated), options);

    std::optional<saofara::ir::Module> lowered =
        saofara::tests::fuzz::lower_source(data, size);

    if (lowered) {
        (void)saofara::ir::optimize_module(std::move(*lowered), options);
    }

    return 0;
}
