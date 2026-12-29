#include "saofara/cli/options.hpp"
#include "commands_internal.hpp"

#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/protocol/json.hpp"
#include "saofara/protocol/transport.hpp"

#include <cstdio>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace saofara::cli::detail {

using Compilation = saofara::protocol::Analysis;
using CliOptions = saofara::cli::Options;

void emit_json_value(
    const saofara::protocol::json::Value& value,
    bool pretty
) {
    std::cout << value.dump(pretty) << '\n';
}

void emit_machine_error(
    const CliOptions& options,
    std::string_view operation,
    std::string_view code,
    std::string_view message
) {
    emit_json_value(
        saofara::protocol::error_response(
            options.request_id,
            operation,
            code,
            message
        ),
        options.diagnostics_format != "jsonl"
    );
}

void emit_diagnostic_stream(
    const std::vector<saofara::diagnostics::Diagnostic>& diagnostics,
    std::string_view request_id
) {
    for (const auto& diagnostic : diagnostics) {
        std::cout
            << saofara::protocol::diagnostic_message(diagnostic, request_id)
                   .dump()
            << '\n';
    }
}

[[nodiscard]] bool is_machine_diagnostics(const CliOptions& options) {
    return options.diagnostics_format != "human";
}

std::string quote_lexeme(std::string_view text) {
    std::string result;
    result.reserve(text.size() + 2);
    result.push_back('"');

    for (char character : text) {
        const auto value = static_cast<unsigned char>(character);

        switch (value) {
            case '\\': result += "\\\\"; break;
            case '"': result += "\\\""; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default:
                if (value < 0x20 || value >= 0x7F) {
                    char buffer[8];
                    std::snprintf(
                        buffer,
                        sizeof(buffer),
                        "\\x%02X",
                        static_cast<unsigned int>(value)
                    );
                    result += buffer;
                } else {
                    result.push_back(static_cast<char>(value));
                }
        }
    }

    result.push_back('"');
    return result;
}

void print_diagnostic(const saofara::diagnostics::Diagnostic& diagnostic) {
    std::cerr
        << saofara::diagnostics::severity_name(diagnostic.severity)
        << '[' << diagnostic.code << "]: "
        << diagnostic.message << "\n\n";

    std::cerr
        << "  --> " << diagnostic.source
        << ':' << diagnostic.range.start.line
        << ':' << diagnostic.range.start.column << "\n\n";

    std::cerr
        << "  Phase: "
        << saofara::diagnostics::phase_name(diagnostic.phase) << "\n\n";

    std::cerr
        << "  Explanation:\n"
        << "  " << diagnostic.explanation << "\n\n";
}

void print_diagnostics(const Compilation& compilation) {
    for (const auto& diagnostic : compilation.diagnostics) {
        print_diagnostic(diagnostic);
    }
}

} // namespace saofara::cli::detail
