#include "ir_fuzz_support.hpp"

#include "saofara/ir/validator.hpp"

#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
    const saofara::ir::Module module = saofara::tests::fuzz::make_ir(data, size);
    (void)saofara::ir::validate_module(module);
    return 0;
}
