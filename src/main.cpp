
#include "saofara/lexer/lexer.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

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

namespace {

void print_usage(std::ostream& output) {
    output
        << "Usage:\n"
        << "  saofara                     Show compiler information.\n"
        << "  saofara --dump-tokens FILE  Lex FILE and print the token stream.\n"
        << "  saofara --help              Show this help.\n";
}

bool read_file(const std::string& path, std::string& contents) {
    std::ifstream input(path, std::ios::binary);

    if (!input) {
        return false;
    }

    std::ostringstream buffer;
    buffer << input.rdbuf();

    if (input.bad()) {
        return false;
    }

    contents = buffer.str();
    return true;
}

std::string quote_lexeme(std::string_view text) {
    std::string result;
    result.reserve(text.size() + 2);
    result.push_back('"');

    for (char character : text) {
        const auto value = static_cast<unsigned char>(character);

        switch (value) {
            case '\\': result += "\\\\"; break;
            case '"': result += "\\\""; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default:
                if (value < 0x20 || value >= 0x7F) {
                    char buffer[8];
                    std::snprintf(
                        buffer,
                        sizeof(buffer),
                        "\\x%02X",
                        static_cast<unsigned int>(value)
                    );
                    result += buffer;
                } else {
                    result.push_back(static_cast<char>(value));
                }
        }
    }

    result.push_back('"');
    return result;
}

void print_diagnostic(const saofara::diagnostics::Diagnostic& diagnostic) {
    std::cerr
        << saofara::diagnostics::severity_name(diagnostic.severity)
        << '[' << diagnostic.code << "]: "
        << diagnostic.message << "\n\n";

    std::cerr
        << "  --> " << diagnostic.source
        << ':' << diagnostic.range.start.line
        << ':' << diagnostic.range.start.column << "\n\n";

    std::cerr
        << "  Explanation:\n"
        << "  " << diagnostic.explanation << "\n\n";
}

int dump_tokens(const std::string& path) {
    std::string source;

    if (!read_file(path, source)) {
        std::cerr << "error: cannot read '" << path << "'\n";
        return 1;
    }

    saofara::lexer::Lexer lexer(source, path);
    const auto tokens = lexer.tokenize();

    for (const auto& token : tokens) {
        std::cout
            << saofara::lexer::token_type_name(token.type)
            << ' ' << quote_lexeme(token.lexeme)
            << ' ' << token.span.start.line
            << ':' << token.span.start.column
            << '-' << token.span.end.line
            << ':' << token.span.end.column
            << '\n';
    }

    bool has_error = false;

    for (const auto& diagnostic : lexer.diagnostics()) {
        if (diagnostic.severity == saofara::diagnostics::Severity::Error) {
            has_error = true;
        }

        print_diagnostic(diagnostic);
    }

    return has_error ? 1 : 0;
}

} // namespace

int main(int argc, char* argv[]) {
    const std::vector<std::string> arguments(argv + 1, argv + argc);

    if (arguments.empty()) {
        saofara::print_banner();

        std::cout << "SAOFARA compiler foundation initialized.\n";

        return 0;
    }

    const std::string& command = arguments.front();

    if (command == "--help" || command == "-h") {
        print_usage(std::cout);
        return 0;
    }

    if (command == "--dump-tokens") {
        if (arguments.size() != 2) {
            std::cerr
                << "error: --dump-tokens requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_tokens(arguments[1]);
    }

    std::cerr << "error: unknown option '" << command << "'\n\n";
    print_usage(std::cerr);

    return 2;
}
