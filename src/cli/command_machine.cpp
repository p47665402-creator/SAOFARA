#include "commands_internal.hpp"

#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/protocol/compiler.hpp"
#include "saofara/protocol/export.hpp"
#include "saofara/protocol/json.hpp"
#include "saofara/runtime/interpreter.hpp"
#include "saofara/runtime/io_host.hpp"

#include "saofara/verify/verifier.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace saofara::cli::detail {

namespace {
constexpr std::size_t max_machine_output_bytes = 16U * 1024U * 1024U;
}

class MachineIoHost final : public saofara::runtime::IoHost {
public:
    [[nodiscard]] saofara::runtime::IoReadResult read_line(
        std::size_t
    ) override {
        return {saofara::runtime::IoStatus::EndOfFile, {}, {}};
    }

    [[nodiscard]] saofara::runtime::IoWriteResult write(
        saofara::runtime::IoStream stream,
        std::string_view bytes
    ) override {
        std::string& destination =
            stream == saofara::runtime::IoStream::Stdout ? stdout_ : stderr_;
        if (bytes.size() > max_machine_output_bytes -
                std::min(max_machine_output_bytes, destination.size())) {
            return {
                saofara::runtime::IoStatus::Error,
                0,
                "machine protocol output limit exceeded"
            };
        }
        destination.append(bytes.data(), bytes.size());
        return {
            saofara::runtime::IoStatus::Success,
            bytes.size(),
            {}
        };
    }

    [[nodiscard]] const std::string& stdout_text() const noexcept {
        return stdout_;
    }

private:
    std::string stdout_;
    std::string stderr_;
};


int check_file_machine(const std::string& path, const saofara::cli::Options& options) {
    std::string source;

    if (!read_file(path, source)) {
        emit_machine_error(
            options,
            "check",
            saofara::diagnostics::agent_codes::source_unavailable,
            "Cannot read '" + path + "'."
        );
        return 2;
    }

    saofara::protocol::Analysis compilation = compile_source(std::move(source), path);
    const bool valid = !compilation.has_errors();

    if (options.diagnostics_format == "jsonl") {
        emit_diagnostic_stream(compilation.diagnostics, options.request_id);
    }

    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "check",
            saofara::protocol::analysis_result(valid, compilation.diagnostics)
        ),
        options.diagnostics_format != "jsonl"
    );

    return valid ? 0 : 1;
}

int verify_file_machine(const std::string& path, const saofara::cli::Options& options) {
    std::string source;

    if (!read_file(path, source)) {
        emit_machine_error(
            options,
            "verify",
            saofara::diagnostics::agent_codes::source_unavailable,
            "Cannot read '" + path + "'."
        );
        return 2;
    }

    saofara::protocol::Analysis compilation = compile_source(std::move(source), path);
    std::vector<saofara::diagnostics::Diagnostic> diagnostics =
        compilation.diagnostics;
    bool verification_ok = false;
    saofara::protocol::json::Value contracts =
        saofara::protocol::json::Value::array();

    if (!compilation.has_errors() && compilation.program) {
        const saofara::verify::VerificationResult verified =
            saofara::verify::verify_program(*compilation.program);
        verification_ok = verified.ok;
        diagnostics.insert(
            diagnostics.end(),
            verified.diagnostics.begin(),
            verified.diagnostics.end()
        );

        for (const auto& contract : verified.contracts) {
            saofara::protocol::json::Value entry =
                saofara::protocol::json::Value::object();
            entry.set(
                "function",
                saofara::protocol::json::Value::string(
                    contract.function_name
                )
            );
            entry.set(
                "kind",
                saofara::protocol::json::Value::string(
                    contract.kind == saofara::ast::ContractKind::Requires
                        ? "requires"
                        : "ensures"
                )
            );
            entry.set(
                "status",
                saofara::protocol::json::Value::string(
                    std::string(
                        saofara::verify::contract_status_name(contract.status)
                    )
                )
            );
            entry.set(
                "span",
                saofara::protocol::span_value(contract.span)
            );
            contracts.push(std::move(entry));
        }
    }

    if (options.diagnostics_format == "jsonl") {
        emit_diagnostic_stream(diagnostics, options.request_id);
    }

    saofara::protocol::json::Value result =
        saofara::protocol::analysis_result(
            !compilation.has_errors(),
            diagnostics
        );
    result.set(
        "verification_ok",
        saofara::protocol::json::Value::boolean(verification_ok)
    );
    result.set("contracts", std::move(contracts));

    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "verify",
            std::move(result)
        ),
        options.diagnostics_format != "jsonl"
    );

    return verification_ok ? 0 : 1;
}

int run_file_machine(const std::string& path, const saofara::cli::Options& options) {
    std::string source;

    if (!read_file(path, source)) {
        emit_machine_error(
            options,
            "run",
            saofara::diagnostics::agent_codes::source_unavailable,
            "Cannot read '" + path + "'."
        );
        return 2;
    }

    saofara::protocol::Analysis compilation = compile_source(std::move(source), path);

    if (compilation.has_errors() || !compilation.program) {
        if (options.diagnostics_format == "jsonl") {
            emit_diagnostic_stream(
                compilation.diagnostics,
                options.request_id
            );
        }

        saofara::protocol::json::Value result =
            saofara::protocol::analysis_result(
                false,
                compilation.diagnostics
            );
        result.set(
            "executed",
            saofara::protocol::json::Value::boolean(false)
        );
        result.set("runtime_ok", saofara::protocol::json::Value::boolean(false));
        result.set("exit_code", saofara::protocol::json::Value::null());

        emit_json_value(
            saofara::protocol::success_response(
                options.request_id,
                "run",
                std::move(result)
            ),
            options.diagnostics_format != "jsonl"
        );
        return 1;
    }

    MachineIoHost io_host;
    saofara::runtime::Interpreter interpreter(
        *compilation.program,
        path,
        &io_host
    );
    saofara::runtime::Interpreter::Result result = interpreter.run();

    std::vector<saofara::diagnostics::Diagnostic> diagnostics =
        compilation.diagnostics;
    diagnostics.insert(
        diagnostics.end(),
        result.diagnostics.begin(),
        result.diagnostics.end()
    );

    if (options.diagnostics_format == "jsonl") {
        emit_diagnostic_stream(diagnostics, options.request_id);
    }

    saofara::protocol::json::Value json_result =
        saofara::protocol::analysis_result(true, diagnostics);
    json_result.set(
        "executed",
        saofara::protocol::json::Value::boolean(true)
    );
    json_result.set(
        "runtime_ok",
        saofara::protocol::json::Value::boolean(result.ok)
    );
    json_result.set(
        "stdout",
        saofara::protocol::json::Value::string(io_host.stdout_text())
    );
    json_result.set(
        "exit_code",
        result.ok
            ? saofara::protocol::json::Value::number(static_cast<std::int64_t>(result.exit_code))
            : saofara::protocol::json::Value::null()
    );

    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "run",
            std::move(json_result)
        ),
        options.diagnostics_format != "jsonl"
    );

    return result.ok ? result.exit_code : 1;
}

int dump_ir_machine(
    const std::string& path,
    bool optimize,
    const saofara::cli::Options& options
) {
    std::string source;

    if (!read_file(path, source)) {
        emit_machine_error(
            options,
            "dump_ir",
            saofara::diagnostics::agent_codes::source_unavailable,
            "Cannot read '" + path + "'."
        );
        return 2;
    }

    saofara::protocol::Analysis compilation = compile_source(std::move(source), path);

    if (compilation.has_errors() || !compilation.program) {
        saofara::protocol::json::Value result =
            saofara::protocol::analysis_result(
                false,
                compilation.diagnostics
            );
        result.set("optimized", saofara::protocol::json::Value::boolean(optimize));
        result.set("ir", saofara::protocol::json::Value::null());

        emit_json_value(
            saofara::protocol::success_response(
                options.request_id,
                "dump_ir",
                std::move(result)
            ),
            true
        );
        return 1;
    }

    saofara::protocol::Lowering lowering =
        saofara::protocol::lower_program(*compilation.program, optimize);
    std::vector<saofara::diagnostics::Diagnostic> diagnostics =
        compilation.diagnostics;
    diagnostics.insert(
        diagnostics.end(),
        lowering.diagnostics.begin(),
        lowering.diagnostics.end()
    );

    saofara::protocol::json::Value result =
        saofara::protocol::analysis_result(
            lowering.module.has_value(),
            diagnostics
        );
    result.set("optimized", saofara::protocol::json::Value::boolean(optimize));
    result.set(
        "ir",
        lowering.module
            ? saofara::protocol::ir_module_value(*lowering.module)
            : saofara::protocol::json::Value::null()
    );

    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "dump_ir",
            std::move(result)
        ),
        true
    );

    return lowering.module ? 0 : 1;
}

int inspect_file(const std::string& path, const saofara::cli::Options& options) {
    std::string source;

    if (!read_file(path, source)) {
        emit_machine_error(
            options,
            "inspect",
            saofara::diagnostics::agent_codes::source_unavailable,
            "Cannot read '" + path + "'."
        );
        return 2;
    }

    saofara::protocol::Analysis compilation = compile_source(std::move(source), path);

    if (compilation.has_errors() || !compilation.program) {
        saofara::protocol::json::Value result =
            saofara::protocol::analysis_result(
                false,
                compilation.diagnostics
            );
        result.set("program", saofara::protocol::json::Value::null());

        emit_json_value(
            saofara::protocol::success_response(
                options.request_id,
                "inspect",
                std::move(result)
            ),
            true
        );
        return 1;
    }

    saofara::protocol::json::Value result =
        saofara::protocol::analysis_result(true, compilation.diagnostics);
    result.set(
        "program",
        saofara::protocol::inspect_program(
            *compilation.program,
            llvm_backend_available()
        )
    );

    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "inspect",
            std::move(result)
        ),
        true
    );
    return 0;
}

int capabilities_command(const saofara::cli::Options& options) {
    emit_json_value(
        saofara::protocol::success_response(
            options.request_id,
            "capabilities",
            saofara::protocol::capabilities_value(llvm_backend_available())
        ),
        true
    );
    return 0;
}

} // namespace saofara::cli::detail
