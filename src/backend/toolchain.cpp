#include "saofara/backend/llvm_backend.hpp"

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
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

class TemporaryDirectory {
public:
    explicit TemporaryDirectory(std::filesystem::path path)
        : path_(std::move(path)) {}

    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;

    ~TemporaryDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept {
        return path_;
    }

private:
    std::filesystem::path path_;
};

std::optional<std::filesystem::path> create_temporary_directory(
    std::string& error
) {
    std::error_code code;
    const std::filesystem::path base =
        std::filesystem::temp_directory_path(code);

    if (code) {
        error = "cannot locate the temporary directory: " + code.message();
        return std::nullopt;
    }

#if defined(__unix__) || defined(__APPLE__)
    const std::string pattern =
        (base / "saofara-native-XXXXXX").string();
    std::vector<char> buffer(pattern.begin(), pattern.end());
    buffer.push_back('\0');

    if (mkdtemp(buffer.data()) == nullptr) {
        error = "cannot create a temporary directory: " +
                std::string(std::strerror(errno));
        return std::nullopt;
    }

    return std::filesystem::path(buffer.data());
#else
    std::random_device random;

    for (int attempt = 0; attempt < 32; ++attempt) {
        std::ostringstream name;
        name << "saofara-native-" << std::hex
             << (static_cast<std::uint64_t>(random()) << 32U)
             << static_cast<std::uint64_t>(random());
        const std::filesystem::path candidate = base / name.str();

        if (!std::filesystem::create_directory(candidate, code)) {
            if (!code) {
                continue;
            }

            error = "cannot create a temporary directory: " + code.message();
            return std::nullopt;
        }

        std::filesystem::permissions(
            candidate,
            std::filesystem::perms::owner_all,
            std::filesystem::perm_options::replace,
            code
        );

        if (code) {
            std::error_code ignored;
            std::filesystem::remove_all(candidate, ignored);
            error = "cannot restrict the temporary directory: " +
                    code.message();
            return std::nullopt;
        }

        return candidate;
    }

    error = "cannot create a unique temporary directory";
    return std::nullopt;
#endif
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

struct CommandResult {
    bool started = false;
    bool signaled = false;
    int exit_code = 0;
    int signal = 0;
};

CommandResult run_shell_command(const std::string& command) {
    const int status = std::system(command.c_str());

    if (status == -1) {
        return {};
    }

#if defined(__unix__) || defined(__APPLE__)
    if (WIFEXITED(status)) {
        return {true, false, WEXITSTATUS(status), 0};
    }

    if (WIFSIGNALED(status)) {
        const int signal = WTERMSIG(status);
        return {true, true, 128 + signal, signal};
    }

    return {true, false, 128, 0};
#else
    return {true, false, status, 0};
#endif
}

std::string describe_command_failure(
    const CommandResult& status,
    const std::string& command
) {
    if (!status.started) {
        return "native toolchain could not be started (command: " + command +
               ")";
    }

    if (status.signaled) {
        return "native toolchain terminated by signal " +
               std::to_string(status.signal) + " (command: " + command + ")";
    }

    if (status.exit_code == 127) {
        return "native toolchain executable was not found (exit status 127; "
               "command: " + command + ")";
    }

    return "native toolchain failed with exit status " +
           std::to_string(status.exit_code) + " (command: " + command + ")";
}

bool compile_ir(
    const std::string& ir,
    const std::string& output_path,
    bool object_only,
    std::string& error
) {
    std::optional<std::filesystem::path> directory =
        create_temporary_directory(error);

    if (!directory) {
        return false;
    }

    TemporaryDirectory cleanup(*directory);
    const std::filesystem::path source = cleanup.path() / "module.ll";

    if (!write_text_file(source, ir, error)) {
        return false;
    }

    const std::string clang = clang_executable();
    const std::string command = quote_shell(clang) +
                                " -Wno-override-module -x ir " +
                                (object_only ? "-c " : "") +
                                quote_shell(source.string()) + " -o " +
                                quote_shell(output_path);
    const CommandResult status = run_shell_command(command);

    if (!status.started || status.signaled || status.exit_code != 0) {
        error = describe_command_failure(status, command);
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

namespace {

struct ProcessResult {
    bool launched = false;
    bool signaled = false;
    int exit_code = 0;
    int signal = 0;
    std::string error;
};

ProcessResult run_executable(const std::filesystem::path& executable) {
#if defined(__unix__) || defined(__APPLE__)
    const std::string path = executable.string();
    char* arguments[] = {
        const_cast<char*>(path.c_str()),
        nullptr
    };
    pid_t process = 0;
    const int spawn_status = posix_spawn(
        &process,
        path.c_str(),
        nullptr,
        nullptr,
        arguments,
        environ
    );

    if (spawn_status != 0) {
        ProcessResult result;
        result.error = "cannot start native executable: " +
                       std::string(std::strerror(spawn_status));
        return result;
    }

    int status = 0;

    while (waitpid(process, &status, 0) < 0) {
        if (errno == EINTR) {
            continue;
        }

        ProcessResult result;
        result.error = "cannot wait for native executable: " +
                       std::string(std::strerror(errno));
        return result;
    }

    if (WIFEXITED(status)) {
        ProcessResult result;
        result.launched = true;
        result.exit_code = WEXITSTATUS(status);
        return result;
    }

    if (WIFSIGNALED(status)) {
        ProcessResult result;
        result.launched = true;
        result.signaled = true;
        result.signal = WTERMSIG(status);
        result.exit_code = 128 + result.signal;
        return result;
    }

    ProcessResult result;
    result.launched = true;
    result.exit_code = 128;
    return result;
#else
    const std::string command = "\"" + executable.string() + "\"";
    const int status = std::system(command.c_str());

    if (status == -1) {
        ProcessResult result;
        result.error = "cannot start native executable";
        return result;
    }

    ProcessResult result;
    result.launched = true;
    result.exit_code = status;
    return result;
#endif
}

} // namespace

NativeResult run_native(const ir::Module& module) {
    NativeResult result;
    std::string error;
    std::optional<std::filesystem::path> directory =
        create_temporary_directory(error);

    if (!directory) {
        result.error = std::move(error);
        return result;
    }

    TemporaryDirectory cleanup(*directory);
    const std::filesystem::path executable = cleanup.path() / "program.out";

    if (!emit_executable(module, executable.string(), error)) {
        result.error = std::move(error);
        return result;
    }

    const ProcessResult process = run_executable(executable);

    if (!process.launched) {
        result.error = process.error;
        return result;
    }

    if (process.signaled) {
        result.error = "native executable terminated by signal " +
                       std::to_string(process.signal);
        return result;
    }

    result.ok = true;
    result.exit_code = process.exit_code;
    return result;
}

} // namespace saofara::backend
