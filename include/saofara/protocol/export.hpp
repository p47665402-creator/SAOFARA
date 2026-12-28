#ifndef SAOFARA_PROTOCOL_EXPORT_HPP
#define SAOFARA_PROTOCOL_EXPORT_HPP

#include "saofara/ast/ast.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/ir/ir.hpp"
#include "saofara/protocol/json.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace saofara::protocol {

inline constexpr std::string_view PROTOCOL_VERSION = "1.0";
inline constexpr std::string_view LANGUAGE_NAME = "SAOFARA";
inline constexpr std::string_view LANGUAGE_VERSION = "0.1.1";

[[nodiscard]] json::Value span_value(const support::SourceSpan& span);
[[nodiscard]] json::Value diagnostic_value(
    const diagnostics::Diagnostic& diagnostic
);
[[nodiscard]] json::Value diagnostic_message(
    const diagnostics::Diagnostic& diagnostic,
    std::string_view request_id
);
[[nodiscard]] json::Value diagnostics_array(
    const std::vector<diagnostics::Diagnostic>& diagnostics
);
[[nodiscard]] json::Value analysis_result(
    bool valid,
    const std::vector<diagnostics::Diagnostic>& diagnostics
);
[[nodiscard]] json::Value success_response(
    std::string_view request_id,
    std::string_view operation,
    json::Value result
);
[[nodiscard]] json::Value error_response(
    std::string_view request_id,
    std::string_view operation,
    std::string_view code,
    std::string_view message
);
[[nodiscard]] json::Value capabilities_value(bool llvm_backend);
[[nodiscard]] json::Value inspect_program(
    const ast::Program& program,
    bool llvm_backend
);
[[nodiscard]] json::Value ir_module_value(const ir::Module& module);

} // namespace saofara::protocol

#endif // SAOFARA_PROTOCOL_EXPORT_HPP
