#include "sandbox_platform.hpp"

#if defined(_WIN32)

#include <algorithm>
#include <atomic>
#include <chrono>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace saofara::backend {
namespace {

using namespace std::chrono_literals;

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

} // namespace

SandboxResult run_sandboxed_windows(
    const std::vector<std::string>& arguments,
    const SandboxPolicy& policy,
    const SandboxCapabilities& capabilities
) {
    SandboxResult result;
    result.backend = capabilities.backend;
    result.isolation_degraded =
        !capabilities.filesystem_restriction ||
        policy.mode == SandboxMode::Disabled ||
        (policy.mode == SandboxMode::BestEffort &&
         !capabilities.mandatory_satisfied);

    if (arguments.empty()) {
        result.error = "cannot start an empty command";
        return result;
    }

    if (policy.timeout <= 0ms) {
        result.error = "process timeout must be positive";
        return result;
    }

    if (policy.mode == SandboxMode::Required &&
        !capabilities.mandatory_satisfied) {
        result.error =
            "required native sandbox is unavailable: " +
            capabilities.detail;
        return result;
    }

    const std::wstring application = widen(arguments[0]);
    std::wstring command_line = build_windows_command_line(arguments);

    if (application.empty() || command_line.empty()) {
        result.error = "cannot encode process command line";
        return result;
    }

    HANDLE job = CreateJobObjectW(nullptr, nullptr);

    if (job == nullptr) {
        if (policy.mode == SandboxMode::Required) {
            result.error = "cannot create the process job object: " +
                           windows_error_message(GetLastError());
            return result;
        }
    } else {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION information{};
        information.BasicLimitInformation.LimitFlags =
            JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE |
            JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;

        if (policy.cpu_time_limit.count() > 0) {
            information.BasicLimitInformation.LimitFlags |=
                JOB_OBJECT_LIMIT_PROCESS_TIME;
            information.BasicLimitInformation
                .PerProcessUserTimeLimit.QuadPart =
                static_cast<LONGLONG>(policy.cpu_time_limit.count()) *
                10'000'000LL;
        }

        if (policy.memory_limit_bytes > 0) {
            information.BasicLimitInformation.LimitFlags |=
                JOB_OBJECT_LIMIT_PROCESS_MEMORY |
                JOB_OBJECT_LIMIT_JOB_MEMORY;
            const SIZE_T bytes = static_cast<SIZE_T>(
                std::min<std::uint64_t>(
                    policy.memory_limit_bytes,
                    std::numeric_limits<SIZE_T>::max()
                )
            );
            information.ProcessMemoryLimit = bytes;
            information.JobMemoryLimit = bytes;
        }

        if (policy.process_limit > 0) {
            information.BasicLimitInformation.LimitFlags |=
                JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
            information.BasicLimitInformation.ActiveProcessLimit =
                static_cast<DWORD>(policy.process_limit);
        }

        if (!SetInformationJobObject(
                job,
                JobObjectExtendedLimitInformation,
                &information,
                static_cast<DWORD>(sizeof(information))
            )) {
            const DWORD code = GetLastError();
            (void)CloseHandle(job);

            if (policy.mode == SandboxMode::Required) {
                result.error =
                    "cannot configure the process job object: " +
                    windows_error_message(code);
                return result;
            }

            job = nullptr;
        }
    }

    if (job != nullptr) {
        JOBOBJECT_BASIC_UI_RESTRICTIONS restrictions{};
        restrictions.UIRestrictionsClass =
            JOB_OBJECT_UILIMIT_DESKTOP |
            JOB_OBJECT_UILIMIT_DISPLAYSETTINGS |
            JOB_OBJECT_UILIMIT_EXITWINDOWS |
            JOB_OBJECT_UILIMIT_GLOBALATOMS |
            JOB_OBJECT_UILIMIT_HANDLES |
            JOB_OBJECT_UILIMIT_READCLIPBOARD |
            JOB_OBJECT_UILIMIT_SYSTEMPARAMETERS |
            JOB_OBJECT_UILIMIT_WRITECLIPBOARD;

        if (!SetInformationJobObject(
                job,
                JobObjectBasicUIRestrictions,
                &restrictions,
                static_cast<DWORD>(sizeof(restrictions))
            ) && policy.mode == SandboxMode::Required) {
            const DWORD code = GetLastError();
            (void)CloseHandle(job);
            result.error = "cannot apply job UI restrictions: " +
                           windows_error_message(code);
            return result;
        }
    }

    HANDLE stdout_read = nullptr;
    HANDLE stdout_write = nullptr;
    SECURITY_ATTRIBUTES pipe_security{};
    pipe_security.nLength = sizeof(pipe_security);
    pipe_security.bInheritHandle = TRUE;
    if (!CreatePipe(&stdout_read, &stdout_write, &pipe_security, 0)) {
        const DWORD code = GetLastError();
        if (job != nullptr) {
            (void)CloseHandle(job);
        }
        result.error = "cannot create process stdout pipe: " +
                       windows_error_message(code);
        return result;
    }
    if (!SetHandleInformation(stdout_read, HANDLE_FLAG_INHERIT, 0)) {
        const DWORD code = GetLastError();
        (void)CloseHandle(stdout_read);
        (void)CloseHandle(stdout_write);
        if (job != nullptr) {
            (void)CloseHandle(job);
        }
        result.error = "cannot configure process stdout pipe: " +
                       windows_error_message(code);
        return result;
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    startup.wShowWindow = SW_HIDE;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = stdout_write;
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);

    PROCESS_INFORMATION process{};

    const std::wstring working_directory =
        policy.working_directory.empty()
            ? std::wstring{}
            : policy.working_directory.wstring();

    if (!CreateProcessW(
            application.c_str(),
            command_line.data(),
            nullptr,
            nullptr,
            TRUE,
            CREATE_SUSPENDED | CREATE_NO_WINDOW,
            nullptr,
            policy.working_directory.empty()
                ? nullptr
                : working_directory.c_str(),
            &startup,
            &process
        )) {
        const DWORD code = GetLastError();

        (void)CloseHandle(stdout_read);
        (void)CloseHandle(stdout_write);
        if (job != nullptr) {
            (void)CloseHandle(job);
        }

        result.error = "cannot start process executable: " +
                       windows_error_message(code);
        return result;
    }

    (void)CloseHandle(stdout_write);
    stdout_write = nullptr;
    if (policy.max_output_bytes == 0) {
        (void)CloseHandle(stdout_read);
        (void)CloseHandle(process.hThread);
        (void)CloseHandle(process.hProcess);
        if (job != nullptr) (void)CloseHandle(job);
        result.error = "maximum captured stdout size must be positive";
        return result;
    }
    std::atomic<bool> output_limit_exceeded{false};
    std::thread output_reader([stdout_read, &result, &policy,
                               &output_limit_exceeded]() {
        char buffer[4096];
        DWORD count = 0;
        while (ReadFile(
                   stdout_read,
                   buffer,
                   static_cast<DWORD>(sizeof(buffer)),
                   &count,
                   nullptr
               ) && count > 0) {
            const std::size_t received = static_cast<std::size_t>(count);
            const std::size_t limit = static_cast<std::size_t>(
                std::min<std::uint64_t>(
                    policy.max_output_bytes,
                    static_cast<std::uint64_t>(
                        std::numeric_limits<std::size_t>::max()
                    )
                )
            );
            const std::size_t retained =
                std::min(limit, result.stdout_text.size());
            if (received > limit - retained) {
                result.stdout_text.append(buffer, limit - retained);
                output_limit_exceeded.store(true);
                break;
            }
            result.stdout_text.append(buffer, received);
        }
        (void)CloseHandle(stdout_read);
    });

    if (job != nullptr && !AssignProcessToJobObject(job, process.hProcess)) {
        const DWORD code = GetLastError();

        if (policy.mode == SandboxMode::Required) {
            (void)TerminateProcess(process.hProcess, 1);
            (void)WaitForSingleObject(process.hProcess, INFINITE);
            (void)CloseHandle(process.hThread);
            (void)CloseHandle(process.hProcess);
            (void)CloseHandle(job);
            output_reader.join();
            result.error = "cannot assign the process to its job object: " +
                           windows_error_message(code);
            return result;
        }

        (void)CloseHandle(job);
        job = nullptr;
        result.isolation_degraded = true;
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
        output_reader.join();

        result.error = "cannot resume process: " +
                       windows_error_message(code);
        return result;
    }

    const auto timeout = static_cast<DWORD>(std::min<std::uint64_t>(
        static_cast<std::uint64_t>(policy.timeout.count()),
        static_cast<std::uint64_t>(INFINITE - 1)
    ));
    DWORD waited = WAIT_TIMEOUT;
    const auto wait_deadline = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(timeout);
    while (std::chrono::steady_clock::now() < wait_deadline) {
        if (output_limit_exceeded.load()) break;
        waited = WaitForSingleObject(process.hProcess, 20);
        if (waited != WAIT_TIMEOUT) break;
    }
    if (output_limit_exceeded.load()) {
        if (job != nullptr) (void)TerminateJobObject(job, 1);
        else (void)TerminateProcess(process.hProcess, 1);
        (void)WaitForSingleObject(process.hProcess, INFINITE);
    } else if (waited == WAIT_TIMEOUT &&
               std::chrono::steady_clock::now() >= wait_deadline) {
        waited = WAIT_TIMEOUT;
    }

    if (output_limit_exceeded.load()) {
        // The reader detected the cap and the process was terminated below.
    } else if (waited == WAIT_TIMEOUT) {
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
        output_reader.join();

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
    output_reader.join();

    if (!has_exit_code) {
        result.error = "cannot read process exit status: " +
                       windows_error_message(exit_code_error);
        return result;
    }

    result.launched = true;
    result.exit_code = static_cast<int>(exit_code);

    if (output_limit_exceeded.load()) {
        result.error = "process stdout exceeded the configured limit of " +
                       std::to_string(policy.max_output_bytes) + " bytes";
    } else if (result.timed_out) {
        result.error = "process timed out after " +
                       std::to_string(policy.timeout.count()) + " ms";
    }

    return result;
}




} // namespace saofara::backend

#endif // _WIN32
