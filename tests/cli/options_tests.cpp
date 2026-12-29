#include "saofara/cli/options.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void test_defaults() {
    std::string error;
    const auto parsed = saofara::cli::parse_options({}, error);

    require(parsed.has_value(), "default options must parse");
    require(error.empty(), "default parsing must not set an error");
    require(parsed->diagnostics_format == "human",
            "human diagnostics must be the default");
    require(parsed->ir_format == "text", "text IR must be the default");
    require(parsed->request_id == "cli", "default request ID must be cli");
    require(!parsed->protocol_jsonl, "JSONL mode must be disabled by default");
    require(parsed->native_sandbox == saofara::backend::SandboxMode::Required,
            "required sandbox must be the default");
    require(parsed->arguments.empty(), "default command arguments must be empty");
}

void test_equals_and_separate_values() {
    std::string error;
    const auto parsed = saofara::cli::parse_options(
        {"--diagnostics-format=json", "--ir-format", "json",
         "--request-id", "request-42", "check", "main.sao"},
        error
    );

    require(parsed.has_value(), "both option value forms must parse");
    require(parsed->diagnostics_format == "json",
            "equals-form diagnostics value must be retained");
    require(parsed->ir_format == "json",
            "separate IR format value must be retained");
    require(parsed->request_id == "request-42",
            "request ID must be retained");
    require(parsed->arguments == std::vector<std::string>{"check", "main.sao"},
            "non-option arguments must preserve order");
}

void test_sandbox_modes() {
    for (const auto& [value, expected] :
         std::vector<std::pair<std::string, saofara::backend::SandboxMode>>{
             {"required", saofara::backend::SandboxMode::Required},
             {"best-effort", saofara::backend::SandboxMode::BestEffort},
             {"disabled", saofara::backend::SandboxMode::Disabled}}) {
        std::string error;
        const auto parsed = saofara::cli::parse_options(
            {"--native-sandbox=" + value},
            error
        );
        require(parsed.has_value(), "valid sandbox mode must parse");
        require(parsed->native_sandbox == expected,
                "sandbox mode must map to its enum value");
    }
}

void test_protocol_aliases() {
    for (const auto& arguments :
         std::vector<std::vector<std::string>>{
             {"--protocol=jsonl"},
             {"--protocol", "jsonl"},
             {"--jsonl"}}) {
        std::string error;
        const auto parsed = saofara::cli::parse_options(arguments, error);
        require(parsed.has_value(), "JSONL alias must parse");
        require(parsed->protocol_jsonl, "JSONL mode must be enabled");
    }
}

void test_invalid_options() {
    const std::vector<std::vector<std::string>> invalid_arguments{
        {"--diagnostics-format=xml"},
        {"--ir-format=yaml"},
        {"--request-id="},
        {"--native-sandbox=unsafe"},
        {"--protocol=xml"},
        {"--request-id"},
        {"--protocol=jsonl", "check", "main.sao"}
    };

    for (const auto& arguments : invalid_arguments) {
        std::string error;
        const auto parsed = saofara::cli::parse_options(arguments, error);
        require(!parsed.has_value(), "invalid option combination must fail");
        require(!error.empty(), "invalid options must explain the failure");
    }
}

} // namespace

int main() {
    test_defaults();
    test_equals_and_separate_values();
    test_sandbox_modes();
    test_protocol_aliases();
    test_invalid_options();

    std::cout << "[PASS] CLI option tests\n";
    return EXIT_SUCCESS;
}
