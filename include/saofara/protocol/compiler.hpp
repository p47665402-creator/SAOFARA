#ifndef SAOFARA_PROTOCOL_COMPILER_HPP
#define SAOFARA_PROTOCOL_COMPILER_HPP

#include "saofara/ast/ast.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/ir/ir.hpp"

#include <optional>
#include <string>
#include <vector>

namespace saofara::protocol {

struct Analysis {
    std::optional<ast::Program> program;
    std::vector<diagnostics::Diagnostic> diagnostics;

    [[nodiscard]] bool has_errors() const;
};

struct Lowering {
    std::optional<ir::Module> module;
    std::vector<diagnostics::Diagnostic> diagnostics;

    [[nodiscard]] bool has_errors() const;
};

[[nodiscard]] Analysis analyze_source(
    std::string source,
    const std::string& path
);

[[nodiscard]] Lowering lower_program(
    const ast::Program& program,
    bool optimize
);

} // namespace saofara::protocol

#endif // SAOFARA_PROTOCOL_COMPILER_HPP
