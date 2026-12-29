#include "saofara/cli/application.hpp"

#include <iostream>
#include <new>
#include <string_view>

namespace saofara {

#ifndef SAOFARA_PROJECT_VERSION
#define SAOFARA_PROJECT_VERSION "0.1.1"
#endif

constexpr std::string_view PROJECT_NAME = "SAOFARA";
constexpr std::string_view PROJECT_VERSION = SAOFARA_PROJECT_VERSION;

void print_banner() {
    std::cout << "================================\n";
    std::cout << "       " << PROJECT_NAME << "\n";
    std::cout << "================================\n";
    std::cout << "Version: " << PROJECT_VERSION << '\n';
    std::cout << "AI-native programming language\n";
#if defined(SAOFARA_HAS_LLVM_BACKEND)
    std::cout << "Compiler status: front end, SAO-IR, interpreter, protocol "
                 "and native backend\n";
#else
    std::cout << "Compiler status: front end, SAO-IR, interpreter and "
                 "protocol\n";
#endif
    std::cout << "================================\n";
}

} // namespace saofara

int main(int argc, char* argv[]) {
    try {
        return saofara::cli::run_cli(argc, argv);
    } catch (const std::bad_alloc&) {
        std::cerr << "error: out of memory while processing the request\n";
        return 1;
    }
}
