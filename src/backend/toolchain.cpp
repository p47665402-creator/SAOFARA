#include "saofara/backend/llvm_backend.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace saofara::backend {

namespace {

using namespace std::chrono_literals;

constexpr std::chrono::milliseconds default_clang_timeout = 60s;
constexpr std::chrono::seconds default_clang_cpu_limit = 60s;
constexpr std::uint64_t default_clang_memory_limit =
    1024ULL * 1024ULL * 1024ULL;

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

struct ProcessOptions {
    std::chrono::milliseconds timeout = 10s;
    std::chrono::milliseconds termination_grace = 250ms;
    std::chrono::seconds cpu_time_limit = 0s;
    std::uint64_t memory_limit_bytes = 0;
};

struct ProcessResult {
    bool launched = false;
    bool timed_out = false;
    bool signaled = false;
    int exit_code = 0;
    int signal = 0;
    std::string error;
};

std::string join_arguments(const std::vector<std::string>& arguments) {
    std::string result;

    for (const auto& argument : arguments) {
        if (!result.empty()) {
            result.push_back(' ');
        }

        result += "'" + argument + "'";
    }

    return result;
}

std::string describe_process_failure(
    const ProcessResult& status,
    const std::vector<std::string>& arguments
) {
    if (!status.error.empty()) {
        return status.error;
    }

    const std::string command = join_arguments(arguments);

    if (status.timed_out) {
        return "process timed out (command: " + command + ")";
    }

    if (status.signaled) {
        return "process terminated by signal " +
               std::to_string(status.signal) + " (command: " + command + ")";
    }

    return "process failed with exit status " +
           std::to_string(status.exit_code) + " (command: " + command + ")";
}

#if defined(__unix__) || defined(__APPLE__)

int set_close_on_exec(int descriptor) {
    const int flags = fcntl(descriptor, F_GETFD);

    if (flags < 0) {
        return errno;
    }

    if (fcntl(descriptor, F_SETFD, flags | FD_CLOEXEC) < 0) {
        return errno;
    }

    return 0;
}

int apply_child_limits(const ProcessOptions& options) {
    if (options.cpu_time_limit.count() > 0) {
        const rlim_t seconds = static_cast<rlim_t>(
            std::min<std::uint64_t>(
                static_cast<std::uint64_t>(options.cpu_time_limit.count()),
                static_cast<std::uint64_t>(
                    std::numeric_limits<rlim_t>::max() - 1
                )
            )
        );
        const rlimit limit{seconds, seconds + 1};

        if (setrlimit(RLIMIT_CPU, &limit) != 0) {
            return errno;
        }
    }

    if (options.memory_limit_bytes > 0) {
        const rlim_t bytes = static_cast<rlim_t>(
            std::min<std::uint64_t>(
                options.memory_limit_bytes,
                static_cast<std::uint64_t>(
                    std::numeric_limits<rlim_t>::max()
                )
            )
        );
        const rlimit limit{bytes, bytes};

        if (setrlimit(RLIMIT_AS, &limit) != 0) {
            return errno;
        }
    }

    return 0;
}

void signal_process_group(pid_t process, int signal) {
    if (kill(-process, signal) != 0) {
        (void)kill(process, signal);
    }
}

ProcessResult status_result(int status) {
    ProcessResult result;
    result.launched = true;

    if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
        return result;
    }

    if (WIFSIGNALED(status)) {
        result.signaled = true;
        result.signal = WTERMSIG(status);
        result.exit_code = 128 + result.signal;
        return result;
    }

    result.exit_code = 128;
    return result;
}

bool reap_process(pid_t process, int& status) {
    while (true) {
        const pid_t waited = waitpid(process, &status, 0);

        if (waited == process) {
            return true;
        }

        if (waited < 0 && errno == EINTR) {
            continue;
        }

        return false;
    }
}

ProcessResult run_process(
    const std::vector<std::string>& arguments,
    const ProcessOptions& options
) {
    ProcessResult result;

    if (arguments.empty()) {
        result.error = "cannot start an empty command";
        return result;
    }

    if (options.timeout <= 0ms) {
        result.error = "process timeout must be positive";
        return result;
    }

    std::vector<char*> argv;
    argv.reserve(arguments.size() + 1);

    for (const auto& argument : arguments) {
        argv.push_back(const_cast<char*>(argument.c_str()));
    }

    argv.push_back(nullptr);

    int error_pipe[2] = {-1, -1};

    if (pipe(error_pipe) != 0) {
        result.error = "cannot create process error pipe: " +
                       std::string(std::strerror(errno));
        return result;
    }

    int close_error = set_close_on_exec(error_pipe[0]);

    if (close_error == 0) {
        close_error = set_close_on_exec(error_pipe[1]);
    }

    if (close_error != 0) {
        (void)close(error_pipe[0]);
        (void)close(error_pipe[1]);
        result.error = "cannot configure process error pipe: " +
                       std::string(std::strerror(close_error));
        return result;
    }

    const pid_t process = fork();

    if (process < 0) {
        result.error = "cannot fork process: " +
                       std::string(std::strerror(errno));
        (void)close(error_pipe[0]);
        (void)close(error_pipe[1]);
        return result;
    }

    if (process == 0) {
        (void)close(error_pipe[0]);
        (void)setpgid(0, 0);

        const int limit_error = apply_child_limits(options);

        if (limit_error != 0) {
            const int value = limit_error;
            (void)write(error_pipe[1], &value, sizeof(value));
            _exit(127);
        }

        execvp(arguments[0].c_str(), argv.data());

        const int exec_error = errno;
        (void)write(error_pipe[1], &exec_error, sizeof(exec_error));
        _exit(127);
    }

    (void)close(error_pipe[1]);
    (void)setpgid(process, process);

    int child_error = 0;
    std::size_t received = 0;
    int read_error = 0;

    while (received < sizeof(child_error)) {
        const ssize_t count = read(
            error_pipe[0],
            reinterpret_cast<char*>(&child_error) + received,
            sizeof(child_error) - received
        );

        if (count > 0) {
            received += static_cast<std::size_t>(count);
            continue;
        }

        if (count == 0) {
            break;
        }

        if (errno == EINTR) {
            continue;
        }

        read_error = errno;
        break;
    }

    (void)close(error_pipe[0]);

    if (read_error != 0) {
        signal_process_group(process, SIGKILL);
        int ignored_status = 0;
        (void)reap_process(process, ignored_status);
        result.error = "cannot read process startup status: " +
                       std::string(std::strerror(read_error));
        return result;
    }

    if (received == sizeof(child_error)) {
        int ignored_status = 0;
        (void)reap_process(process, ignored_status);
        result.error = "cannot start process executable: " +
                       std::string(std::strerror(child_error));
        return result;
    }

    const auto deadline = std::chrono::steady_clock::now() + options.timeout;

    while (true) {
        int status = 0;
        const pid_t waited = waitpid(process, &status, WNOHANG);

        if (waited == process) {
            return status_result(status);
        }

        if (waited < 0) {
            if (errno == EINTR) {
                continue;
            }

            const int wait_error = errno;
            signal_process_group(process, SIGKILL);
            int ignored_status = 0;
            (void)reap_process(process, ignored_status);
            result.error = "cannot wait for process: " +
                           std::string(std::strerror(wait_error));
            return result;
        }

        const auto now = std::chrono::steady_clock::now();
        const auto remaining = deadline - now;

        if (now >= deadline) {
            result.timed_out = true;
            signal_process_group(process, SIGTERM);

            const auto grace_deadline = now + options.termination_grace;
            bool exited = false;

            while (std::chrono::steady_clock::now() < grace_deadline) {
                const pid_t grace_waited = waitpid(process, &status, WNOHANG);

                if (grace_waited == process) {
                    exited = true;
                    break;
                }

                if (grace_waited < 0 && errno != EINTR) {
                    break;
                }

                std::this_thread::sleep_for(5ms);
            }

            if (!exited) {
                signal_process_group(process, SIGKILL);
                int final_status = 0;

                if (reap_process(process, final_status)) {
                    status = final_status;
                }
            }

            ProcessResult timed_out_result = status_result(status);
            timed_out_result.timed_out = true;
            timed_out_result.error =
                "process timed out after " +
                std::to_string(options.timeout.count()) + " ms";
            return timed_out_result;
        }

        const auto poll_interval =
            std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                10ms
            );
        std::this_thread::sleep_for(std::min(remaining, poll_interval));
    }
}

#elif defined(_WIN32)

std::wstring widen(std::string_view value) {
    if (value.empty()) {
        return {};
    }

    const int size = MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        value.data(),
        static_cast<int>(value.size()),
        nullptr,
        0
    );

    if (size <= 0) {
        return {};
    }

    std::wstring result(static_cast<std::size_t>(size), L'\0');
    (void)MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        value.data(),
        static_cast<int>(value.size()),
        result.data(),
        size
    );
    return result;
}

std::wstring quote_windows_argument(const std::wstring& argument) {
    const bool needs_quotes =
        argument.empty() ||
        argument.find_first_of(L" \t\n\v\"") != std::wstring::npos;

    if (!needs_quotes) {
        return argument;
    }

    std::wstring result = L"\"";
    std::size_t backslashes = 0;

    for (const wchar_t character : argument) {
        if (character == L'\\') {
            ++backslashes;
            continue;
        }

        if (character == L'"') {
            result.append(backslashes * 2 + 1, L'\\');
            result.push_back(L'"');
            backslashes = 0;
            continue;
        }

        result.append(backslashes, L'\\');
        backslashes = 0;
        result.push_back(character);
    }

    result.append(backslashes * 2, L'\\');
    result.push_back(L'"');
    return result;
}

std::wstring build_windows_command_line(
    const std::vector<std::string>& arguments
) {
    std::wstring command_line;

    for (const auto& argument : arguments) {
        if (!command_line.empty()) {
            command_line.push_back(L' ');
        }

        command_line += quote_windows_argument(widen(argument));
    }

    return command_line;
}

std::string windows_error_message(DWORD code) {
    return std::error_code(
        static_cast<int>(code),
        std::system_category()
    ).message();
}

ProcessResult run_process(
    const std::vector<std::string>& arguments,
    const ProcessOptions& options
) {
    ProcessResult result;

    if (arguments.empty()) {
        result.error = "cannot start an empty command";
        return result;
    }

    if (options.timeout <= 0ms) {
        result.error = "process timeout must be positive";
        return result;
    }

    const std::wstring application = widen(arguments[0]);
    std::wstring command_line = build_windows_command_line(arguments);

    if (application.empty() || command_line.empty()) {
        result.error = "cannot encode process command line";
        return result;
    }

    HANDLE job = nullptr;

    if (options.memory_limit_bytes > 0 ||
        options.cpu_time_limit.count() > 0) {
        job = CreateJobObjectW(nullptr, nullptr);

        if (job != nullptr) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION information{};
            information.BasicLimitInformation.LimitFlags =
                JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

            if (options.cpu_time_limit.count() > 0) {
                information.BasicLimitInformation.LimitFlags |=
                    JOB_OBJECT_LIMIT_PROCESS_TIME;
                information.BasicLimitInformation
                    .PerProcessUserTimeLimit.QuadPart =
                    static_cast<LONGLONG>(options.cpu_time_limit.count()) *
                    10'000'000LL;
            }

            if (options.memory_limit_bytes > 0) {
                information.BasicLimitInformation.LimitFlags |=
                    JOB_OBJECT_LIMIT_PROCESS_MEMORY;
                information.ProcessMemoryLimit =
                    static_cast<SIZE_T>(std::min<std::uint64_t>(
                        options.memory_limit_bytes,
                        std::numeric_limits<SIZE_T>::max()
                    ));
            }

            if (!SetInformationJobObject(
                    job,
                    JobObjectExtendedLimitInformation,
                    &information,
                    sizeof(information)
                )) {
                (void)CloseHandle(job);
                job = nullptr;
            }
        }
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};

    if (!CreateProcessW(
            application.c_str(),
            command_line.data(),
            nullptr,
            nullptr,
            TRUE,
            CREATE_SUSPENDED,
            nullptr,
            nullptr,
            &startup,
            &process
        )) {
        const DWORD code = GetLastError();

        if (job != nullptr) {
            (void)CloseHandle(job);
        }

        result.error = "cannot start process executable: " +
                       windows_error_message(code);
        return result;
    }

    if (job != nullptr &&
        !AssignProcessToJobObject(job, process.hProcess)) {
        (void)CloseHandle(job);
        job = nullptr;
    }

    if (ResumeThread(process.hThread) == static_cast<DWORD>(-1)) {
        const DWORD code = GetLastError();

        if (job != nullptr) {
            (void)TerminateJobObject(job, 1);
        } else {
            (void)TerminateProcess(process.hProcess, 1);
        }

        (void)WaitForSingleObject(process.hProcess, INFINITE);
        (void)CloseHandle(process.hThread);
        (void)CloseHandle(process.hProcess);

        if (job != nullptr) {
            (void)CloseHandle(job);
        }

        result.error = "cannot resume process: " +
                       windows_error_message(code);
        return result;
    }

    const auto timeout = static_cast<DWORD>(std::min<std::uint64_t>(
        static_cast<std::uint64_t>(options.timeout.count()),
        static_cast<std::uint64_t>(INFINITE - 1)
    ));
    const DWORD waited = WaitForSingleObject(process.hProcess, timeout);

    if (waited == WAIT_TIMEOUT) {
        result.timed_out = true;

        if (job != nullptr) {
            (void)TerminateJobObject(job, 1);
        } else {
            (void)TerminateProcess(process.hProcess, 1);
        }

        (void)WaitForSingleObject(process.hProcess, INFINITE);
    } else if (waited != WAIT_OBJECT_0) {
        const DWORD code = GetLastError();

        if (job != nullptr) {
            (void)TerminateJobObject(job, 1);
        } else {
            (void)TerminateProcess(process.hProcess, 1);
        }

        (void)WaitForSingleObject(process.hProcess, INFINITE);
        (void)CloseHandle(process.hThread);
        (void)CloseHandle(process.hProcess);

        if (job != nullptr) {
            (void)CloseHandle(job);
        }

        result.error = "cannot wait for process: " +
                       windows_error_message(code);
        return result;
    }

    DWORD exit_code = 1;
    const bool has_exit_code = GetExitCodeProcess(
        process.hProcess,
        &exit_code
    ) != 0;
    const DWORD exit_code_error = has_exit_code ? 0 : GetLastError();

    (void)CloseHandle(process.hThread);
    (void)CloseHandle(process.hProcess);

    if (job != nullptr) {
        (void)CloseHandle(job);
    }

    if (!has_exit_code) {
        result.error = "cannot read process exit status: " +
                       windows_error_message(exit_code_error);
        return result;
    }

    result.launched = true;
    result.exit_code = static_cast<int>(exit_code);

    if (result.timed_out) {
        result.error = "process timed out after " +
                       std::to_string(options.timeout.count()) + " ms";
    }

    return result;
}

#else

ProcessResult run_process(
    const std::vector<std::string>&,
    const ProcessOptions&
) {
    ProcessResult result;
    result.error = "process execution is not supported on this platform";
    return result;
}

#endif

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
    std::vector<std::string> arguments{
        clang,
        "-Wno-override-module",
        "-x",
        "ir"
    };

    if (object_only) {
        arguments.emplace_back("-c");
    }

    arguments.push_back(source.string());
    arguments.push_back("-o");
    arguments.push_back(output_path);

    ProcessOptions options;
    options.timeout = default_clang_timeout;
    options.cpu_time_limit = default_clang_cpu_limit;
    options.memory_limit_bytes = default_clang_memory_limit;

    const ProcessResult status = run_process(arguments, options);

    if (!status.launched || status.timed_out || status.signaled ||
        status.exit_code != 0) {
        error = describe_process_failure(status, arguments);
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

NativeResult run_native(
    const ir::Module& module,
    const NativeExecutionOptions& options
) {
    NativeResult result;

    if (options.timeout <= 0ms) {
        result.error = "native execution timeout must be positive";
        return result;
    }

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

    ProcessOptions process_options;
    process_options.timeout = options.timeout;
    process_options.termination_grace = options.termination_grace;
    process_options.cpu_time_limit = options.cpu_time_limit;
    process_options.memory_limit_bytes = options.memory_limit_bytes;

    const std::vector<std::string> arguments{executable.string()};
    const ProcessResult process = run_process(arguments, process_options);
    result.timed_out = process.timed_out;

    if (!process.launched) {
        result.error = describe_process_failure(process, arguments);
        return result;
    }

    if (process.timed_out) {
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
