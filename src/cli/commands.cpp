#include "saofara/cli/commands.hpp"
#include "saofara/diagnostics/diagnostic.hpp"
#include "commands_internal.hpp"

#include "saofara/protocol/transport.hpp"

#include <iostream>
#include <new>
#include <string>
#include <utility>
#include <vector>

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

namespace saofara::cli {

using namespace detail;

int run(int argc, char* argv[]) {
    const std::vector<std::string> raw_arguments(argv + 1, argv + argc);
    std::string option_error;
    std::optional<Options> parsed_options =
        saofara::cli::parse_options(raw_arguments, option_error);

    if (!parsed_options) {
        std::cerr << "error: " << option_error << "\n\n";
        print_usage(std::cerr);
        return 2;
    }

    Options options = std::move(*parsed_options);

    if (options.protocol_jsonl) {
        saofara::protocol::TransportOptions transport_options;
        transport_options.llvm_backend = llvm_backend_available();
        return saofara::protocol::run_jsonl(
            std::cin,
            std::cout,
            transport_options
        );
    }

    if (options.arguments.empty()) {
        saofara::print_banner();
        std::cout << "SAOFARA compiler foundation initialized.\n";
        return 0;
    }

    const std::vector<std::string>& arguments = options.arguments;
    const std::string& command = arguments.front();

    if (command == "--help" || command == "-h") {
        print_usage(std::cout);
        return 0;
    }

    const bool machine_diagnostics = is_machine_diagnostics(options);

    if (command == "--dump-tokens") {
        if (arguments.size() != 2 || machine_diagnostics ||
            options.ir_format != "text") {
            std::cerr << "error: --dump-tokens requires exactly one file "
                         "and no machine output options\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_tokens(arguments[1]);
    }

    if (command == "--dump-ast") {
        if (arguments.size() != 2 || machine_diagnostics ||
            options.ir_format != "text") {
            std::cerr << "error: --dump-ast requires exactly one file "
                         "and no machine output options\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_ast(arguments[1]);
    }

    if (command == "--dump-ir" || command == "--dump-ir-opt") {
        if (arguments.size() != 2) {
            std::cerr << "error: " << command
                      << " requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        const bool optimize = command == "--dump-ir-opt";

        if (options.ir_format == "json") {
            return dump_ir_machine(arguments[1], optimize, options);
        }

        if (machine_diagnostics) {
            std::cerr << "error: --dump-ir uses --ir-format=json for "
                         "machine-readable output\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return dump_ir(arguments[1], optimize);
    }

    if (command == "inspect" || command == "--inspect") {
        if (arguments.size() != 2) {
            std::cerr << "error: inspect requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return inspect_file(arguments[1], options);
    }

    if (command == "capabilities" || command == "--capabilities") {
        if (arguments.size() != 1) {
            std::cerr << "error: capabilities takes no arguments\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return capabilities_command(options);
    }

#ifdef SAOFARA_HAS_LLVM_BACKEND
    if (command == "--emit-llvm") {
        if (arguments.size() != 2 || machine_diagnostics ||
            options.ir_format != "text") {
            std::cerr << "error: --emit-llvm requires exactly one file "
                         "and no machine output options\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return emit_llvm_file(arguments[1]);
    }

    if (command == "--emit-object" || command == "--emit-exe") {
        if (arguments.size() != 4 || arguments[2] != "-o" ||
            machine_diagnostics || options.ir_format != "text") {
            std::cerr << "error: " << command
                      << " requires FILE -o OUTPUT and no machine output "
                         "options\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return emit_native_file(
            arguments[1],
            arguments[3],
            command == "--emit-object"
        );
    }

    if (command == "--run-native") {
        if (arguments.size() != 2 || machine_diagnostics ||
            options.ir_format != "text") {
            std::cerr << "error: --run-native requires exactly one file "
                         "and no machine output options\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return run_native_file(arguments[1], options.native_sandbox);
    }
#endif

    if (command == "check" || command == "--check") {
        if (arguments.size() != 2 || options.ir_format != "text") {
            std::cerr << "error: check requires exactly one file and "
                         "no IR format option\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return machine_diagnostics
            ? check_file_machine(arguments[1], options)
            : check_file(arguments[1]);
    }

    if (command == "verify" || command == "--verify") {
        if (arguments.size() != 2 || options.ir_format != "text") {
            std::cerr << "error: verify requires exactly one file and "
                         "no IR format option\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return machine_diagnostics
            ? verify_file_machine(arguments[1], options)
            : verify_file(arguments[1]);
    }

    if (command == "run" || command == "--run") {
        if (arguments.size() != 2 || options.ir_format != "text") {
            std::cerr << "error: run requires exactly one file and "
                         "no IR format option\n\n";
            print_usage(std::cerr);
            return 2;
        }

        return machine_diagnostics
            ? run_file_machine(arguments[1], options)
            : run_file(arguments[1]);
    }

    if (command == "format" || command == "--format") {
        if (arguments.size() != 2) {
            std::cerr << "error: format requires exactly one file\n\n";
            print_usage(std::cerr);
            return 2;
        }

        if (machine_diagnostics) {
            emit_machine_error(
                options,
                "format",
                saofara::diagnostics::agent_codes::format_not_supported,
                "Source formatting is not implemented in SAOFARA 0.1.0."
            );
            return 1;
        }

        std::cerr << "error: source formatting is not implemented\n";
        return 1;
    }

    std::cerr << "error: unknown option '" << command << "'\n\n";
    print_usage(std::cerr);

    return 2;
}

} // namespace saofara::cli
