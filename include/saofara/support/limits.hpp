#ifndef SAOFARA_SUPPORT_LIMITS_HPP
#define SAOFARA_SUPPORT_LIMITS_HPP

#include <cstddef>

namespace saofara::support {

struct ResourceLimits {
    std::size_t max_source_bytes = 8U * 1024U * 1024U;
    std::size_t max_tokens = 1024U * 1024U;
    std::size_t max_ast_nodes = 1024U * 1024U;
    std::size_t max_parse_depth = 512;
    std::size_t max_semantic_depth = 512;
    std::size_t max_ir_functions = 65536;
    std::size_t max_ir_blocks = 1024U * 1024U;
    std::size_t max_ir_values = 2U * 1024U * 1024U;
    std::size_t max_ir_instructions = 2U * 1024U * 1024U;
    std::size_t max_optimizer_iterations = 32;
};

} // namespace saofara::support

#endif // SAOFARA_SUPPORT_LIMITS_HPP
