
#ifndef SAOFARA_DIAGNOSTICS_DIAGNOSTIC_HPP
#define SAOFARA_DIAGNOSTICS_DIAGNOSTIC_HPP

#include "saofara/support/source.hpp"

#include <string>
#include <string_view>

namespace saofara::diagnostics {

enum class Severity {
    Error,
    Warning,
    Information
};

enum class Phase {
    Lexical,
    Parsing,
    Semantic,
    TypeChecking,
    Numeric,
    Memory,
    Verification,
    CodeGeneration,
    Build,
    Runtime,
    Internal
};

[[nodiscard]] constexpr std::string_view
severity_name(Severity severity) noexcept {
    switch (severity) {
        case Severity::Error: return "error";
        case Severity::Warning: return "warning";
        case Severity::Information: return "information";
    }

    return "unknown";
}

[[nodiscard]] constexpr std::string_view
phase_name(Phase phase) noexcept {
    switch (phase) {
        case Phase::Lexical: return "lexical_analysis";
        case Phase::Parsing: return "parsing";
        case Phase::Semantic: return "semantic_analysis";
        case Phase::TypeChecking: return "type_checking";
        case Phase::Numeric: return "numeric_validation";
        case Phase::Memory: return "memory_analysis";
        case Phase::Verification: return "verification";
        case Phase::CodeGeneration: return "code_generation";
        case Phase::Build: return "build";
        case Phase::Runtime: return "runtime";
        case Phase::Internal: return "internal";
    }

    return "unknown";
}

struct Diagnostic {
    std::string code;
    Severity severity = Severity::Error;
    Phase phase = Phase::Lexical;
    std::string message;
    std::string source;
    support::SourceSpan range;
    std::string explanation;
};

[[nodiscard]] inline Diagnostic make_diagnostic(
    std::string_view code,
    Severity severity,
    Phase phase,
    std::string_view message,
    std::string_view source,
    support::SourceSpan range,
    std::string_view explanation
) {
    Diagnostic diagnostic;

    diagnostic.code = std::string(code);
    diagnostic.severity = severity;
    diagnostic.phase = phase;
    diagnostic.message = std::string(message);
    diagnostic.source = std::string(source);
    diagnostic.range = range;
    diagnostic.explanation = std::string(explanation);

    return diagnostic;
}

namespace lex_codes {

inline constexpr std::string_view invalid_character = "SAO-LEX-001";
inline constexpr std::string_view unterminated_string = "SAO-LEX-002";
inline constexpr std::string_view newline_in_string = "SAO-LEX-003";
inline constexpr std::string_view source_too_large = "SAO-LEX-004";
inline constexpr std::string_view token_limit = "SAO-LEX-005";
inline constexpr std::string_view nul_in_string = "SAO-LEX-006";
inline constexpr std::string_view invalid_utf8_string = "SAO-LEX-007";

} // namespace lex_codes

namespace parse_codes {

inline constexpr std::string_view expected_token = "SAO-PARSE-001";
inline constexpr std::string_view unexpected_token = "SAO-PARSE-002";
inline constexpr std::string_view invalid_declaration = "SAO-PARSE-003";
inline constexpr std::string_view expected_type = "SAO-PARSE-004";
inline constexpr std::string_view expected_expression = "SAO-PARSE-005";
inline constexpr std::string_view nesting_too_deep = "SAO-PARSE-006";
inline constexpr std::string_view node_limit = "SAO-PARSE-007";

} // namespace parse_codes

namespace semantic_codes {

inline constexpr std::string_view undeclared_identifier = "SAO-SEM-001";
inline constexpr std::string_view duplicate_declaration = "SAO-SEM-002";
inline constexpr std::string_view invalid_main = "SAO-SEM-003";
inline constexpr std::string_view semantic_depth_limit = "SAO-SEM-004";

} // namespace semantic_codes

namespace type_codes {

inline constexpr std::string_view mismatch = "SAO-TYPE-001";
inline constexpr std::string_view invalid_operation = "SAO-TYPE-002";
inline constexpr std::string_view immutable_assignment = "SAO-TYPE-003";
inline constexpr std::string_view invalid_argument = "SAO-TYPE-004";
inline constexpr std::string_view invalid_return = "SAO-TYPE-005";
inline constexpr std::string_view literal_out_of_range = "SAO-TYPE-006";
inline constexpr std::string_view invalid_condition = "SAO-TYPE-007";
inline constexpr std::string_view invalid_operands = "SAO-TYPE-008";
inline constexpr std::string_view invalid_call = "SAO-TYPE-009";
inline constexpr std::string_view missing_return = "SAO-TYPE-010";
inline constexpr std::string_view invalid_contract = "SAO-TYPE-011";
inline constexpr std::string_view non_exhaustive_match = "SAO-TYPE-012";
inline constexpr std::string_view unreachable_arm = "SAO-TYPE-013";
inline constexpr std::string_view invalid_pattern = "SAO-TYPE-014";

} // namespace type_codes

namespace generic_codes {

inline constexpr std::string_view duplicate_type_parameter = "SAO-GEN-001";

} // namespace generic_codes

namespace numeric_codes {

inline constexpr std::string_view overflow = "SAO-NUM-001";
inline constexpr std::string_view underflow = "SAO-NUM-002";
inline constexpr std::string_view division_by_zero = "SAO-NUM-003";
inline constexpr std::string_view remainder_by_zero = "SAO-NUM-004";
inline constexpr std::string_view invalid_literal_range = "SAO-NUM-005";
inline constexpr std::string_view invalid_type_combination = "SAO-NUM-006";
inline constexpr std::string_view invalid_float_operation = "SAO-NUM-007";
inline constexpr std::string_view conversion_failed = "SAO-NUM-008";

} // namespace numeric_codes

namespace runtime_codes {

inline constexpr std::string_view stack_exhaustion = "SAO-RUN-001";
inline constexpr std::string_view execution_limit = "SAO-RUN-002";
inline constexpr std::string_view missing_entry_point = "SAO-RUN-003";
inline constexpr std::string_view internal_error = "SAO-RUN-004";
inline constexpr std::string_view contract_violation = "SAO-RUN-005";
inline constexpr std::string_view bounds_check = "SAO-RUN-006";
inline constexpr std::string_view io_error = "SAO-IO-001";

} // namespace runtime_codes

namespace ownership_codes {

inline constexpr std::string_view use_after_move = "SAO-OWN-001";
inline constexpr std::string_view requires_move = "SAO-OWN-002";
inline constexpr std::string_view move_global = "SAO-OWN-003";
inline constexpr std::string_view move_copyable = "SAO-OWN-004";
inline constexpr std::string_view move_in_contract = "SAO-OWN-005";
inline constexpr std::string_view self_move = "SAO-OWN-006";
inline constexpr std::string_view move_borrowed = "SAO-OWN-007";
inline constexpr std::string_view assign_borrowed = "SAO-OWN-008";
inline constexpr std::string_view requires_borrow = "SAO-OWN-009";
inline constexpr std::string_view invalid_borrow = "SAO-OWN-010";
inline constexpr std::string_view reference_escape = "SAO-OWN-011";
inline constexpr std::string_view reference_assignment = "SAO-OWN-012";
inline constexpr std::string_view borrow_conflict = "SAO-OWN-013";
inline constexpr std::string_view mutable_borrow_immutable = "SAO-OWN-014";
inline constexpr std::string_view mutable_borrow_global = "SAO-OWN-015";

} // namespace ownership_codes

namespace verification_codes {

inline constexpr std::string_view contract_violation = "SAO-VER-001";
inline constexpr std::string_view contract_runtime_checked = "SAO-VER-002";

} // namespace verification_codes

namespace ir_codes {

inline constexpr std::string_view lowering_failure = "SAO-IR-001";
inline constexpr std::string_view invalid_module = "SAO-IR-002";
inline constexpr std::string_view unsupported_construct = "SAO-IR-003";
inline constexpr std::string_view resource_limit = "SAO-IR-004";

} // namespace ir_codes

namespace agent_codes {

inline constexpr std::string_view invalid_request = "SAO-AGENT-001";
inline constexpr std::string_view unsupported_protocol = "SAO-AGENT-002";
inline constexpr std::string_view invalid_json = "SAO-AGENT-003";
inline constexpr std::string_view unsupported_operation = "SAO-AGENT-004";
inline constexpr std::string_view format_not_supported = "SAO-AGENT-005";
inline constexpr std::string_view source_unavailable = "SAO-AGENT-006";
inline constexpr std::string_view internal_error = "SAO-AGENT-007";
inline constexpr std::string_view request_too_large = "SAO-AGENT-008";

} // namespace agent_codes

} // namespace saofara::diagnostics

#endif // SAOFARA_DIAGNOSTICS_DIAGNOSTIC_HPP
