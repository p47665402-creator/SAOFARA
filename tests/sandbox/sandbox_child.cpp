#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#if defined(__SANITIZE_ADDRESS__)
#include <sanitizer/lsan_interface.h>
#define SAOFARA_HELPER_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#include <sanitizer/lsan_interface.h>
#define SAOFARA_HELPER_ASAN 1
#endif
#endif


#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {

int spawn_child() {
#if defined(_WIN32)
    std::wstring executable(MAX_PATH, L'\0');
    const DWORD length = GetModuleFileNameW(
        nullptr,
        executable.data(),
        static_cast<DWORD>(executable.size())
    );

    if (length == 0 || static_cast<std::size_t>(length) >= executable.size()) {
        return 46;
    }

    executable.resize(length);
    std::wstring command = L"\"" + executable + L"\" exit";

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};

    if (!CreateProcessW(
            executable.c_str(),
            command.data(),
            nullptr,
            nullptr,
            FALSE,
            0,
            nullptr,
            nullptr,
            &startup,
            &process
        )) {
        return 46;
    }

    (void)WaitForSingleObject(process.hProcess, INFINITE);
    (void)CloseHandle(process.hThread);
    (void)CloseHandle(process.hProcess);
    return 0;
#else
    const pid_t child = fork();

    if (child < 0) {
        return 46;
    }

    if (child == 0) {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        _exit(0);
    }

    int status = 0;
    (void)waitpid(child, &status, 0);
    return 0;
#endif
}

} // namespace

int main(int argc, char** argv) {
#ifdef SAOFARA_HELPER_ASAN
    __lsan_disable();
#endif

    if (argc < 2) {
        return 64;
    }

    const std::string mode = argv[1];

    if (mode == "exit") {
        return 0;
    }

    if (mode == "write_exact") {
        const std::string payload(8192, 'x');
        std::cout.write(payload.data(), static_cast<std::streamsize>(payload.size()));
        std::cout.flush();
        return std::cout ? 0 : 70;
    }

    if (mode == "flood") {
        const std::string chunk(4096, 'x');
        while (true) {
            std::cout.write(chunk.data(), static_cast<std::streamsize>(chunk.size()));
            std::cout.flush();
            if (!std::cout) return 70;
        }
    }

    if (mode == "sleep") {
        std::this_thread::sleep_for(std::chrono::seconds(5));
        return 0;
    }

    if (mode == "memory") {
        try {
            std::vector<char> memory(64ULL * 1024ULL * 1024ULL, 'x');
            volatile char sink = memory[0];
            (void)sink;
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        } catch (...) {
            return 45;
        }
        return 0;
    }

    if (mode == "write" && argc >= 3) {
        std::ofstream output(argv[2], std::ios::binary);
        if (!output) {
            return 42;
        }
        output << "escape";
        return output ? 0 : 42;
    }

    if (mode == "read" && argc >= 3) {
        std::ifstream input(argv[2], std::ios::binary);
        return input ? 0 : 43;
    }

    if (mode == "spawn") {
        return spawn_child();
    }

    if (mode == "network") {
#if defined(_WIN32)
        return 47;
#else
        const int socket_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (socket_fd < 0) {
            return 47;
        }
        (void)close(socket_fd);
        return 0;
#endif
    }

    if (mode == "exec") {
#if defined(_WIN32)
        return 44;
#else
        execl("/bin/sh", "sh", "-c", "exit 0", nullptr);
        return 44;
#endif
    }

    return 65;
}
