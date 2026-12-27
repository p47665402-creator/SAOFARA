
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

} // namespace lex_codes

} // namespace saofara::diagnostics

#endif // SAOFARA_DIAGNOSTICS_DIAGNOSTIC_HPP
