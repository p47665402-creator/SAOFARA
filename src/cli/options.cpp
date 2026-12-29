#include "saofara/cli/options.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara::cli {
namespace {

[[nodiscard]] std::optional<std::string> option_value(
    const std::vector<std::string>& arguments,
    std::size_t& index,
    std::string_view name,
    std::string& error
) {
    const std::string argument = arguments[index];
    const std::string prefix = std::string(name) + "=";

    if (argument.rfind(prefix, 0) == 0) {
        return argument.substr(prefix.size());
    }

    if (argument == name) {
        if (index + 1 >= arguments.size()) {
            error = "missing value after '" + std::string(name) + "'";
            return std::nullopt;
        }

        ++index;
        return arguments[index];
    }

    return std::nullopt;
}

} // namespace

std::optional<Options> parse_options(
    const std::vector<std::string>& arguments,
    std::string& error
) {
    Options options;

    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const std::string& argument = arguments[index];

        if (auto value = option_value(
                arguments,
                index,
                "--diagnostics-format",
                error
            )) {
            options.diagnostics_format = std::move(*value);
            continue;
        }

        if (auto value = option_value(arguments, index, "--ir-format", error)) {
            options.ir_format = std::move(*value);
            continue;
        }

        if (auto value = option_value(arguments, index, "--request-id", error)) {
            options.request_id = std::move(*value);
            continue;
        }

        if (auto value = option_value(
                arguments,
                index,
                "--native-sandbox",
                error
            )) {
            if (*value == "required") {
                options.native_sandbox = backend::SandboxMode::Required;
            } else if (*value == "best-effort") {
                options.native_sandbox = backend::SandboxMode::BestEffort;
            } else if (*value == "disabled") {
                options.native_sandbox = backend::SandboxMode::Disabled;
            } else {
                error = "unsupported native sandbox mode '" + *value + "'";
                return std::nullopt;
            }

            continue;
        }

        if (auto value = option_value(arguments, index, "--protocol", error)) {
            if (*value != "jsonl") {
                error = "unsupported protocol '" + *value + "'";
                return std::nullopt;
            }

            options.protocol_jsonl = true;
            continue;
        }

        if (argument == "--jsonl") {
            options.protocol_jsonl = true;
            continue;
        }

        options.arguments.push_back(argument);
    }

    if (!error.empty()) {
        return std::nullopt;
    }

    if (options.diagnostics_format != "human" &&
        options.diagnostics_format != "json" &&
        options.diagnostics_format != "jsonl") {
        error = "unsupported diagnostics format '" +
                options.diagnostics_format + "'";
        return std::nullopt;
    }

    if (options.ir_format != "text" && options.ir_format != "json") {
        error = "unsupported IR format '" + options.ir_format + "'";
        return std::nullopt;
    }

    if (options.request_id.empty()) {
        error = "request id must not be empty";
        return std::nullopt;
    }

    if (options.protocol_jsonl && !options.arguments.empty()) {
        error = "--protocol=jsonl does not accept command arguments";
        return std::nullopt;
    }

    return options;
}

} // namespace saofara::cli
