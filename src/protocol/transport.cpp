#include "saofara/protocol/transport.hpp"

#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/protocol/compiler.hpp"
#include "saofara/protocol/export.hpp"
#include "saofara/protocol/json.hpp"
#include "saofara/verify/verifier.hpp"

#include <cstdint>
#include <exception>
#include <initializer_list>
#include <istream>
#include <new>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara::protocol {

namespace {

enum class LineReadStatus {
    End,
    Line,
    TooLong,
    Error
};

[[nodiscard]] LineReadStatus read_bounded_line(
    std::istream& input,
    std::string& line
) {
    line.clear();
    char character = '\0';

    while (input.get(character)) {
        if (character == '\n') {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            return LineReadStatus::Line;
        }

        if (line.size() >= MAX_JSONL_REQUEST_BYTES) {
            while (input.get(character) && character != '\n') {
            }

            return LineReadStatus::TooLong;
        }

        line.push_back(character);
    }

    if (input.bad()) {
        return LineReadStatus::Error;
    }

    if (!line.empty()) {
        if (line.back() == '\r') {
            line.pop_back();
        }

        return LineReadStatus::Line;
    }

    return LineReadStatus::End;
}

[[nodiscard]] std::string request_identifier(
    const json::Value& request,
    std::size_t line_number
) {
    if (const json::Value* value = request.find("request_id");
        value != nullptr && value->is_string() && !value->as_string().empty()) {
        return std::string(value->as_string());
    }

    return "request-" + std::to_string(line_number);
}

[[nodiscard]] std::string request_operation(const json::Value& request) {
    if (const json::Value* value = request.find("operation");
        value != nullptr && value->is_string()) {
        return std::string(value->as_string());
    }

    return {};
}

[[nodiscard]] std::string input_source_name(
    const json::Value& input,
    const std::string& fallback
) {
    for (const std::string_view key : {"source_name", "path"}) {
        if (const json::Value* value = input.find(key);
            value != nullptr && value->is_string() &&
            !value->as_string().empty()) {
            return std::string(value->as_string());
        }
    }

    return fallback;
}

[[nodiscard]] json::Value request_error(
    std::string_view request_id,
    std::string_view operation,
    std::string_view code,
    std::string_view message
) {
    return error_response(request_id, operation, code, message);
}

[[nodiscard]] json::Value analyze_operation(
    std::string source,
    const std::string& source_name,
    std::string_view request_id,
    std::string_view operation
) {
    Analysis analysis = analyze_source(std::move(source), source_name);
    json::Value result = analysis_result(
        !analysis.has_errors(),
        analysis.diagnostics
    );

    if (operation == "analyze") {
        result.set(
            "globals",
            json::Value::number(static_cast<std::uint64_t>(
                analysis.program ? analysis.program->globals.size() : 0
            ))
        );
        result.set(
            "functions",
            json::Value::number(static_cast<std::uint64_t>(
                analysis.program ? analysis.program->functions.size() : 0
            ))
        );
    }

    return success_response(request_id, operation, std::move(result));
}

[[nodiscard]] json::Value compile_operation(
    std::string source,
    const std::string& source_name,
    bool optimize,
    std::string_view request_id,
    std::string_view operation
) {
    Analysis analysis = analyze_source(std::move(source), source_name);

    if (analysis.has_errors() || !analysis.program) {
        json::Value result = analysis_result(false, analysis.diagnostics);
        result.set("ir", json::Value::null());
        return success_response(request_id, operation, std::move(result));
    }

    Lowering lowering = lower_program(*analysis.program, optimize);
    std::vector<diagnostics::Diagnostic> diagnostics = analysis.diagnostics;
    diagnostics.insert(
        diagnostics.end(),
        lowering.diagnostics.begin(),
        lowering.diagnostics.end()
    );
    const bool valid = lowering.module.has_value();
    json::Value result = analysis_result(valid, diagnostics);
    result.set(
        "ir",
        lowering.module ? ir_module_value(*lowering.module)
                        : json::Value::null()
    );
    return success_response(request_id, operation, std::move(result));
}

[[nodiscard]] json::Value verify_operation(
    std::string source,
    const std::string& source_name,
    std::string_view request_id,
    std::string_view operation
) {
    Analysis analysis = analyze_source(std::move(source), source_name);
    std::vector<diagnostics::Diagnostic> diagnostics = analysis.diagnostics;
    bool verification_ok = false;
    json::Value contracts = json::Value::array();

    if (!analysis.has_errors() && analysis.program) {
        const verify::VerificationResult verified =
            verify::verify_program(*analysis.program);
        verification_ok = verified.ok;
        diagnostics.insert(
            diagnostics.end(),
            verified.diagnostics.begin(),
            verified.diagnostics.end()
        );

        for (const verify::ContractReport& contract : verified.contracts) {
            json::Value entry = json::Value::object();
            entry.set(
                "function",
                json::Value::string(contract.function_name)
            );
            entry.set(
                "kind",
                json::Value::string(
                    contract.kind == ast::ContractKind::Requires
                        ? "requires"
                        : "ensures"
                )
            );
            entry.set(
                "status",
                json::Value::string(
                    std::string(verify::contract_status_name(contract.status))
                )
            );
            entry.set("span", span_value(contract.span));
            contracts.push(std::move(entry));
        }
    }

    json::Value result = analysis_result(!analysis.has_errors(), diagnostics);
    result.set("verification_ok", json::Value::boolean(verification_ok));
    result.set("contracts", std::move(contracts));
    return success_response(request_id, operation, std::move(result));
}

[[nodiscard]] json::Value inspect_operation(
    std::string source,
    const std::string& source_name,
    const TransportOptions& options,
    std::string_view request_id,
    std::string_view operation
) {
    Analysis analysis = analyze_source(std::move(source), source_name);

    if (analysis.has_errors() || !analysis.program) {
        json::Value result = analysis_result(false, analysis.diagnostics);
        result.set("program", json::Value::null());
        return success_response(request_id, operation, std::move(result));
    }

    json::Value result = analysis_result(true, analysis.diagnostics);
    result.set(
        "program",
        inspect_program(*analysis.program, options.llvm_backend)
    );
    return success_response(request_id, operation, std::move(result));
}

[[nodiscard]] json::Value process_request(
    const json::Value& request,
    std::size_t line_number,
    const TransportOptions& options
) {
    const std::string request_id = request_identifier(request, line_number);
    const std::string operation = request_operation(request);

    if (!request.is_object()) {
        return request_error(
            request_id,
            operation,
            diagnostics::agent_codes::invalid_request,
            "The request must be a JSON object."
        );
    }

    if (const json::Value* version = request.find("protocol_version");
        version != nullptr) {
        if (!version->is_string()) {
            return request_error(
                request_id,
                operation,
                diagnostics::agent_codes::invalid_request,
                "protocol_version must be a string."
            );
        }

        if (version->as_string() != PROTOCOL_VERSION) {
            return request_error(
                request_id,
                operation,
                diagnostics::agent_codes::unsupported_protocol,
                "Unsupported protocol version '" +
                    std::string(version->as_string()) + "'."
            );
        }
    }

    if (operation.empty()) {
        return request_error(
            request_id,
            operation,
            diagnostics::agent_codes::invalid_request,
            "The request must name an operation."
        );
    }

    if (operation == "capabilities") {
        return success_response(
            request_id,
            operation,
            capabilities_value(options.llvm_backend)
        );
    }

    if (operation == "format") {
        return request_error(
            request_id,
            operation,
            diagnostics::agent_codes::format_not_supported,
            "Source formatting is not implemented in SAOFARA 0.1.0."
        );
    }

    if (operation != "analyze" && operation != "check" &&
        operation != "compile" && operation != "validate" &&
        operation != "diagnostics" && operation != "verify" &&
        operation != "inspect") {
        return request_error(
            request_id,
            operation,
            diagnostics::agent_codes::unsupported_operation,
            "Unsupported operation '" + operation + "'."
        );
    }

    const json::Value* input = request.find("input");

    if (input == nullptr || !input->is_object()) {
        return request_error(
            request_id,
            operation,
            diagnostics::agent_codes::invalid_request,
            "The request must provide an 'input' object."
        );
    }

    const json::Value* source = input->find("source");

    if (source == nullptr || !source->is_string()) {
        return request_error(
            request_id,
            operation,
            diagnostics::agent_codes::invalid_request,
            "The request must provide 'input.source' as a string."
        );
    }

    const std::string source_name = input_source_name(
        *input,
        "<request>"
    );

    if (operation == "compile") {
        bool optimize = false;

        if (const json::Value* value = input->find("optimize");
            value != nullptr && !value->is_null()) {
            if (!value->is_boolean()) {
                return request_error(
                    request_id,
                    operation,
                    diagnostics::agent_codes::invalid_request,
                    "'input.optimize' must be a boolean."
                );
            }

            optimize = value->as_boolean();
        }

        return compile_operation(
            std::string(source->as_string()),
            source_name,
            optimize,
            request_id,
            operation
        );
    }

    if (operation == "verify") {
        return verify_operation(
            std::string(source->as_string()),
            source_name,
            request_id,
            operation
        );
    }

    if (operation == "inspect") {
        return inspect_operation(
            std::string(source->as_string()),
            source_name,
            options,
            request_id,
            operation
        );
    }

    return analyze_operation(
        std::string(source->as_string()),
        source_name,
        request_id,
        operation
    );
}

} // namespace

int run_jsonl(
    std::istream& input,
    std::ostream& output,
    const TransportOptions& options
) {
    std::string line;
    std::size_t line_number = 0;

    try {
        while (true) {
            const LineReadStatus status = read_bounded_line(input, line);

            if (status == LineReadStatus::End) {
                break;
            }

            ++line_number;

            if (status == LineReadStatus::TooLong) {
                output << request_error(
                    "request-" + std::to_string(line_number),
                    "unknown",
                    diagnostics::agent_codes::request_too_large,
                    "JSONL request exceeds the " +
                        std::to_string(MAX_JSONL_REQUEST_BYTES) +
                        "-byte limit."
                ).dump() << '\n';

                continue;
            }

            if (status == LineReadStatus::Error) {
                output << request_error(
                    "request-" + std::to_string(line_number + 1),
                    "unknown",
                    diagnostics::agent_codes::internal_error,
                    "The JSONL input stream failed."
                ).dump() << '\n';
                return 1;
            }

            if (line.empty()) {
                continue;
            }

            std::string error;
            std::optional<json::Value> request = json::parse(line, error);

            if (!request) {
                output << request_error(
                    "request-" + std::to_string(line_number),
                    "unknown",
                    diagnostics::agent_codes::invalid_json,
                    error
                ).dump() << '\n';

                continue;
            }

            try {
                output << process_request(*request, line_number, options).dump()
                       << '\n';
            } catch (const std::exception& exception) {
                output << request_error(
                    request_identifier(*request, line_number),
                    request_operation(*request),
                    diagnostics::agent_codes::internal_error,
                    exception.what()
                ).dump() << '\n';
            }
        }

        return 0;
    } catch (const std::bad_alloc&) {
        output << request_error(
            "request-" + std::to_string(line_number + 1),
            "unknown",
            diagnostics::agent_codes::internal_error,
            "JSONL request processing exhausted available memory."
        ).dump() << '\n';
        return 1;
    }
}

} // namespace saofara::protocol
