#pragma once

#include "saofara/cli/options.hpp"

#include <iosfwd>
#include <string>
#include <string_view>

namespace saofara::cli::detail {

void print_usage(std::ostream& output);
[[nodiscard]] bool llvm_backend_available() noexcept;
[[nodiscard]] bool is_machine_diagnostics(const Options& options);

void emit_machine_error(
    const Options& options,
    std::string_view operation,
    std::string_view code,
    std::string_view message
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
