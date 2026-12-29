#ifndef SAOFARA_CLI_OPTIONS_HPP
#define SAOFARA_CLI_OPTIONS_HPP

#include "saofara/backend/sandbox_mode.hpp"

#include <optional>
#include <string>
#include <vector>

namespace saofara::cli {

struct Options {
    std::string diagnostics_format = "human";
    std::string ir_format = "text";
    std::string request_id = "cli";
    bool protocol_jsonl = false;
    backend::SandboxMode native_sandbox = backend::SandboxMode::Required;
    std::vector<std::string> arguments;
};

[[nodiscard]] std::optional<Options> parse_options(
    const std::vector<std::string>& arguments,
    std::string& error
);

} // namespace saofara::cli

#endif // SAOFARA_CLI_OPTIONS_HPP
