#pragma once

#include "saofara/cli/options.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "saofara/ir/ir.hpp"
#include "saofara/protocol/compiler.hpp"
#include "saofara/protocol/json.hpp"

#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace saofara::cli::detail {

void print_usage(std::ostream& output);
bool read_file(const std::string& path, std::string& contents);
saofara::protocol::Analysis compile_source(std::string source, const std::string& path);
[[nodiscard]] bool llvm_backend_available() noexcept;
[[nodiscard]] bool is_machine_diagnostics(const Options& options);
void emit_json_value(const saofara::protocol::json::Value& value, bool pretty);
void emit_diagnostic_stream(
    const std::vector<saofara::diagnostics::Diagnostic>& diagnostics,
    std::string_view request_id
);
std::string quote_lexeme(std::string_view text);
void print_diagnostic(const saofara::diagnostics::Diagnostic& diagnostic);
void print_diagnostics(const saofara::protocol::Analysis& compilation);

void emit_machine_error(
    const Options& options,
    std::string_view operation,
    std::string_view code,
    std::string_view message
);

std::optional<saofara::ir::Module> prepare_ir(
    const std::string& path,
    bool optimize,
    int& exit_code
);

int dump_tokens(const std::string& path);
int check_file(const std::string& path);
int verify_file(const std::string& path);
int dump_ast(const std::string& path);
int dump_ir(const std::string& path, bool optimize);
int check_file_machine(const std::string& path, const Options& options);
int verify_file_machine(const std::string& path, const Options& options);
int run_file_machine(const std::string& path, const Options& options);
int dump_ir_machine(
    const std::string& path,
    bool optimize,
    const Options& options
);
int inspect_file(const std::string& path, const Options& options);
int capabilities_command(const Options& options);
int run_file(const std::string& path);

#ifdef SAOFARA_HAS_LLVM_BACKEND
int emit_llvm_file(const std::string& path);
int emit_native_file(
    const std::string& path,
    const std::string& output_path,
    bool object_only
);
int run_native_file(
    const std::string& path,
    saofara::backend::SandboxMode sandbox_mode
);
#endif

} // namespace saofara::cli::detail
