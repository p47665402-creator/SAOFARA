
#include <iostream>
#include <string_view>

namespace saofara {

constexpr std::string_view PROJECT_NAME = "SAOFARA";
constexpr std::string_view PROJECT_VERSION = "0.1.0";

void print_banner() {
    std::cout << "================================\n";
    std::cout << "       " << PROJECT_NAME << "\n";
    std::cout << "================================\n";
    std::cout << "Version: " << PROJECT_VERSION << '\n';
    std::cout << "AI-native programming language\n";
    std::cout << "Compiler status: Initial development\n";
    std::cout << "================================\n";
}

} // namespace saofara

int main() {
    saofara::print_banner();

    std::cout << "SAOFARA compiler foundation initialized.\n";

    return 0;
}
