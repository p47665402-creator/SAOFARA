#include "saofara/backend/llvm_backend.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <system_error>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

namespace saofara::backend {

namespace {

std::string quote_shell(const std::string& value) {
    std::string result = "'";

    for (const char character : value) {
        if (character == '\'') {
            result += "'\\''";
        } else {
            result.push_back(character);
        }
    }

    result.push_back('\'');
    return result;
}

std::filesystem::path temporary_path(std::string_view suffix) {
    std::random_device random;
    std::ostringstream name;
    name << "saofara-native-" << random() << suffix;
    return std::filesystem::temp_directory_path() / name.str();
}

bool write_text_file(
    const std::filesystem::path& path,
    const std::string& text,
    std::string& error
) {
    std::ofstream output(path, std::ios::binary);

    if (!output) {
        error = "cannot write '" + path.string() + "'";
        return false;
    }

    output << text;

    if (!output) {
        error = "cannot write '" + path.string() + "'";
        return false;
    }

    return true;
}

int run_command(const std::string& command) {
    const int status = std::system(command.c_str());

    if (status == -1) {
        return 127;
    }

#if defined(__unix__) || defined(__APPLE__)
    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }

    return 128;
#else
    return status;
#endif
}

bool compile_ir(
    const std::string& ir,
    const std::string& output_path,
    bool object_only,
    std::string& error
) {
    const std::filesystem::path source = temporary_path(".ll");

    if (!write_text_file(source, ir, error)) {
        return false;
    }

    const std::string clang = clang_executable();
    std::string command = quote_shell(clang) +
                          " -Wno-override-module -x ir " +
                          (object_only ? "-c " : "") +
                          quote_shell(source.string()) + " -o " +
                          quote_shell(output_path);
    const int status = run_command(command);
    std::error_code ignored;
    std::filesystem::remove(source, ignored);

    if (status != 0) {
        error = "native toolchain failed with exit status " +
                std::to_string(status) + " (command: " + command + ")";
        return false;
    }

    return true;
}

} // namespace

std::string clang_executable() {
    if (const char* configured = std::getenv("SAOFARA_CLANG");
        configured != nullptr && *configured != '\0') {
        return configured;
    }

#ifdef SAOFARA_CLANG_EXECUTABLE
    return SAOFARA_CLANG_EXECUTABLE;
#else
    return "clang";
#endif
}

bool emit_object(
    const ir::Module& module,
    const std::string& output_path,
    std::string& error
) {
    const EmitResult emitted = emit_llvm(module);

    if (!emitted.ok) {
        error = emitted.error;
        return false;
    }

    return compile_ir(emitted.text, output_path, true, error);
}

bool emit_executable(
    const ir::Module& module,
    const std::string& output_path,
    std::string& error
) {
    const EmitResult emitted = emit_llvm(module);

    if (!emitted.ok) {
        error = emitted.error;
        return false;
    }

    return compile_ir(emitted.text, output_path, false, error);
}

NativeResult run_native(const ir::Module& module) {
    NativeResult result;
    const std::filesystem::path executable = temporary_path(".out");
    std::string error;

    if (!emit_executable(module, executable.string(), error)) {
        result.error = std::move(error);
        return result;
    }

    const int status = run_command(quote_shell(executable.string()));
    std::error_code ignored;
    std::filesystem::remove(executable, ignored);

    if (status == 127 || status == 128) {
        result.error = "native executable could not be run";
        return result;
    }

    result.ok = true;
    result.exit_code = status;
    return result;
}

} // namespace saofara::backend
