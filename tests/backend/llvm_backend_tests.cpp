#include "../support/test_support.hpp"

#include "saofara/backend/llvm_backend.hpp"
#include "saofara/backend/sandbox.hpp"
#include "saofara/runtime/io_host.hpp"
#include "saofara/ir/lowerer.hpp"
#include "saofara/ir/optimizer.hpp"
#include "saofara/ir/validator.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <system_error>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

void fail(const std::string& message) {
    std::cerr << "[FAIL] " << message << '\n';
    std::exit(EXIT_FAILURE);
}

void require(bool condition, const std::string& message) {
    if (!condition) {
        fail(message);
    }
}

class CapturingIoHost final : public saofara::runtime::IoHost {
public:
    [[nodiscard]] saofara::runtime::IoReadResult read_line(
        std::size_t
    ) override {
        return {saofara::runtime::IoStatus::EndOfFile, {}, {}};
    }

    [[nodiscard]] saofara::runtime::IoWriteResult write(
        saofara::runtime::IoStream stream,
        std::string_view bytes
    ) override {
        if (stream == saofara::runtime::IoStream::Stdout) {
            output.append(bytes);
        }
        return {
            saofara::runtime::IoStatus::Success,
            bytes.size(),
            {}
        };
    }

    std::string output;
};

saofara::ir::Module lower_valid(
    std::string_view source,
    const std::string& label
) {
    auto compilation = test_support::compile_source(
        std::string(source),
        label
    );

    if (compilation.has_errors() || !compilation.program) {
        std::string details;
        for (const auto& diagnostic : compilation.diagnostics) {
            details += " [" + diagnostic.code + "] " + diagnostic.message;
        }
        fail("Expected valid source: " + label + details);
    }

    saofara::ir::Lowerer lowerer(*compilation.program);
    saofara::ir::LoweringResult lowered = lowerer.lower();

    if (!lowered.ok) {
        fail("Expected successful lowering: " + label);
    }

    saofara::ir::OptimizationResult optimized =
        saofara::ir::optimize_module(std::move(lowered.module));

    if (!optimized.ok) {
        std::string details;
        for (const auto& diagnostic : optimized.diagnostics) {
            details += " [" + diagnostic.code + "] " + diagnostic.message;
        }
        fail("Expected successful optimization: " + label + details);
    }

    const saofara::ir::ValidationResult validation =
        saofara::ir::validate_module(optimized.module);

    if (!validation.ok) {
        fail("Expected valid optimized IR: " + label);
    }

    return std::move(optimized.module);
}

saofara::backend::NativeExecutionOptions portable_native_options() {
    saofara::backend::NativeExecutionOptions options;
#if defined(__linux__)
    if (!saofara::backend::probe_sandbox().mandatory_satisfied) {
        options.sandbox_mode = saofara::backend::SandboxMode::BestEffort;
    }
#endif
    return options;
}

void require_native_exit(
    std::string_view source,
    int expected,
    const std::string& label
) {
    const saofara::backend::NativeResult result =
        saofara::backend::run_native(
            lower_valid(source, label),
            portable_native_options()
        );

    if (!result.ok) {
        fail("Native execution failed for " + label + ": " + result.error);
    }

    if (result.exit_code != expected) {
        fail("Native exit status mismatch for " + label + ": expected " +
             std::to_string(expected) + ", got " +
             std::to_string(result.exit_code));
    }

    require(
        !result.sandbox_backend.empty(),
        "Native execution must report its sandbox backend: " + label
    );

#if defined(__linux__)
    const auto capabilities = saofara::backend::probe_sandbox();
    if (capabilities.mandatory_satisfied) {
        require(
            !result.sandbox_degraded,
            "Required Linux sandbox must not run degraded: " + label
        );
    }
#endif
}

void require_native_matches_interpreter(
    std::string_view source,
    const std::string& label
) {
    auto compilation = test_support::compile_source(
        std::string(source),
        label
    );

    if (compilation.has_errors() || !compilation.program) {
        std::string details;
        for (const auto& diagnostic : compilation.diagnostics) {
            details += " [" + diagnostic.code + "] " + diagnostic.message;
        }
        fail("Expected valid source: " + label + details);
    }

    const saofara::runtime::Interpreter::Result interpreted =
        test_support::run(*compilation.program, label);
    const int expected = interpreted.ok ? interpreted.exit_code : 1;
    const saofara::backend::NativeResult native =
        saofara::backend::run_native(
            lower_valid(source, label),
            portable_native_options()
        );

    if (!native.ok) {
        fail("Native execution failed for " + label + ": " + native.error);
    }

    if (native.exit_code != expected) {
        fail("Native/interpreter mismatch for " + label + ": expected " +
             std::to_string(expected) + ", got " +
             std::to_string(native.exit_code));
    }
}

void test_native_matches_interpreter() {
    require_native_matches_interpreter(R"(
fn fib(n: i32) -> i32 {
    if n <= 1 {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}

fn main() -> i32 {
    return fib(10);
}
)", "native/interpreter recursion");

    require_native_matches_interpreter(R"(
let mut total: i32 = 0;

fn main() -> i32 {
    let mut index: i32 = 0;
    while index < 6 {
        total = total + index;
        index = index + 1;
    }
    return total;
}
)", "native/interpreter loop and globals");

    require_native_matches_interpreter(R"(
fn main() -> i32 {
    let zero: i32 = 0;
    if false && (1 / zero > 0) {
        return 1;
    }
    return 0;
}
)", "native/interpreter short-circuit");

    require_native_matches_interpreter(R"(
fn main() -> i32 {
    let value: f64 = 2.0;
    let result: f64 = value * 3.0;
    if result == 6.0 {
        return 0;
    }
    return 1;
}
)", "native/interpreter float");

    require_native_matches_interpreter(R"(
let message: str = "saofara";

fn main() -> i32 {
    if message == "saofara" {
        return 0;
    }
    return 1;
}
)", "native/interpreter string global");

    require_native_matches_interpreter(R"(
fn pass(value: str) -> str {
    return move value;
}

fn main() -> i32 {
    let source: str = "sao";
    let result: str = pass(move source);

    if result == "sao" {
        return 0;
    }

    return 1;
}
)", "native/interpreter ownership move");

    require_native_matches_interpreter(R"(
fn main() -> i32 {
    let maximum: i32 = 2147483647;
    let one: i32 = 1;
    return maximum + one;
}
)", "native/interpreter overflow trap");

    require_native_matches_interpreter(R"(
fn main() -> i32 {
    let zero: i32 = 0;
    return 1 % zero;
}
)", "native/interpreter remainder trap");
}

void test_llvm_emission_shape() {
    const saofara::backend::EmitResult emitted =
        saofara::backend::emit_llvm(lower_valid(R"(
fn main() -> i32 {
    let a: i32 = 20;
    let b: i32 = 22;
    return a + b;
}
)", "LLVM emission shape"));

    require(emitted.ok, "LLVM emission must succeed");
    require(emitted.text.find("define i32 @main") != std::string::npos,
            "LLVM output must define the C entry point");
    require(emitted.text.find("@sao_fn_main") != std::string::npos,
            "LLVM output must define the SAOFARA main function");
    require(emitted.text.find("sao_i32_add") != std::string::npos,
            "LLVM output must use the checked integer helper");
}

void test_llvm_payload_free_enum_emission() {
    const saofara::backend::EmitResult emitted =
        saofara::backend::emit_llvm(lower_valid(R"(
enum Signal {
    Low,
    High,
}

fn current_signal() -> Signal {
    return Signal::High;
}

fn main() -> i32 {
    return 0;
}
)", "LLVM payload-free enum emission"));

    require(emitted.ok, "LLVM must emit payload-free enum construction");
    require(
        emitted.text.find(
            "insertvalue %sao_enum_Signal undef, i32 1, 0"
        ) != std::string::npos,
        "LLVM enum construction must materialize the declared variant tag"
    );
}

void test_llvm_payload_enum_emission() {
    const saofara::backend::EmitResult emitted =
        saofara::backend::emit_llvm(lower_valid(R"(
enum Shape {
    Circle(i32),
    Rect(i32, i32),
    Empty,
}

fn make_shape() -> Shape {
    return Shape::Rect(20, 22);
}

fn main() -> i32 {
    return 0;
}
)", "LLVM payload enum emission"));

    require(emitted.ok, "LLVM must emit payload-bearing enum construction");
    require(
        emitted.text.find("%sao_enum_Shape = type { i32, i32, i32, i32 }") !=
            std::string::npos,
        "LLVM enum layout must include every declared payload field"
    );
    require(
        emitted.text.find("insertvalue %sao_enum_Shape") !=
            std::string::npos,
        "LLVM enum construction must store payload values"
    );
    require(
        emitted.text.find("@sao_enum_payload_Shape_Rect_1") !=
            std::string::npos,
        "LLVM must emit checked payload extraction helpers"
    );
}

void test_native_enums_and_match() {
    require_native_matches_interpreter(R"(
enum Shape {
    Circle(i32),
    Rect(i32, i32),
    Empty,
}

fn area_code(shape: Shape) -> i32 {
    return match shape {
        Shape::Circle(radius) => radius * radius,
        Shape::Rect(width, height) => width + height,
        Shape::Empty => 0,
    };
}

fn main() -> i32 {
    let circle: Shape = Shape::Circle(6);
    let rect: Shape = Shape::Rect(20, 22);
    let empty: Shape = Shape::Empty;
    return area_code(circle) + area_code(rect) + area_code(empty);
}
)", "native/interpreter enum payloads and match");
}

void test_native_nested_enum_patterns() {
    require_native_matches_interpreter(R"(
enum Inner {
    Some(i32),
    None,
}

enum Outer {
    Wrapped(Inner),
    Empty,
}

fn nested_value(value: Outer) -> i32 {
    return match value {
        Outer::Wrapped(Inner::Some(number)) => number,
        Outer::Wrapped(Inner::None) => 17,
        Outer::Empty => -1,
    };
}

fn main() -> i32 {
    let some: Outer = Outer::Wrapped(Inner::Some(42));
    let none: Outer = Outer::Wrapped(Inner::None);
    let empty: Outer = Outer::Empty;
    return nested_value(some) + nested_value(none) + nested_value(empty);
}
)", "native/interpreter nested enum patterns");

    require_native_matches_interpreter(R"(
enum Inner {
    Some(i32),
    None,
}

enum Outer {
    Wrapped(Inner),
    Empty,
}

fn nested_value(value: Outer) -> i32 {
    return match value {
        Outer::Wrapped(Inner::Some(number)) => number,
        Outer::Wrapped(Inner::None) => 17,
        Outer::Empty => -1,
    };
}

fn main() -> i32 {
    let value: Outer = Outer::Wrapped(Inner::None);
    return nested_value(value);
}
)", "native/interpreter nested enum nonmatching payload");
}

void test_native_enum_globals() {
    require_native_matches_interpreter(R"(
enum Status {
    Waiting,
    Ready(i32),
}

let mut current: Status = Status::Ready(40);

fn current_value() -> i32 {
    return match current {
        Status::Waiting => 0,
        Status::Ready(value) => value,
    };
}

fn main() -> i32 {
    let before: i32 = current_value();
    current = Status::Ready(42);
    return before + current_value();
}
)", "native/interpreter enum globals");
}
void test_native_arithmetic_and_calls() {
    require_native_exit(R"(
fn add(a: i32, b: i32) -> i32 {
    return a + b;
}

fn main() -> i32 {
    return add(20, 22);
}
)", 42, "native calls");
}

void test_native_control_flow() {
    require_native_exit(R"(
fn main() -> i32 {
    let mut sum: i32 = 0;
    let mut index: i32 = 0;
    while index < 5 {
        if index == 3 {
            sum = sum + 10;
        } else {
            sum = sum + index;
        }
        index = index + 1;
    }
    return sum;
}
)", 17, "native control flow");
}

void test_native_else_if() {
    require_native_exit(R"(
fn main() -> i32 {
    let mut selected: i32 = 0;
    if false {
        selected = 1;
    } else if false {
        selected = 2;
    } else if true {
        selected = 40 + 2;
    } else {
        selected = 99;
    }
    return selected;
}
)", 42, "native else-if chain");
}

void test_native_globals() {
    require_native_exit(R"(
let mut counter: i32 = 40;

fn bump() -> i32 {
    counter = counter + 2;
    return counter;
}

fn main() -> i32 {
    bump();
    return counter;
}
)", 42, "native globals");
}

void test_native_short_circuit() {
    require_native_exit(R"(
fn main() -> i32 {
    let zero: i32 = 0;
    if false && (1 / zero > 0) {
        return 1;
    }
    if true || (1 / zero > 0) {
        return 0;
    }
    return 2;
}
)", 0, "native short-circuit");
}

void test_native_floats() {
    require_native_exit(R"(
fn main() -> i32 {
    let a: f64 = 1.5;
    let b: f64 = 2.0;
    if a + b == 3.5 {
        return 0;
    }
    return 1;
}
)", 0, "native floats");
}

void test_native_strings() {
    require_native_exit(R"(
fn main() -> i32 {
    let value: str = "saofara";
    if value == "saofara" {
        return 0;
    }
    return 1;
}
)", 0, "native strings");
}

void test_native_output_builtins() {
    const std::string source = R"(
fn main() -> i32 {
    let message: str = "SAOFARA";
    print("Hello ");
    print(&message);
    println("!");
    print_i32(-2048);
    return 0;
}
)";
    auto compilation = test_support::compile_source(
        source, "native output builtins"
    );
    require(
        !compilation.has_errors() && compilation.program,
        "Output builtin source must compile for interpreter comparison"
    );

    CapturingIoHost interpreter_host;
    const saofara::runtime::Interpreter::Result interpreted =
        test_support::run(
            *compilation.program,
            "native output builtins",
            &interpreter_host
        );
    require(interpreted.ok, "Interpreter output builtin execution must succeed");

    const saofara::ir::Module module =
        lower_valid(source, "native output builtins");
    const saofara::backend::EmitResult emitted =
        saofara::backend::emit_llvm(module);

    require(emitted.ok, "Native output builtins must emit valid LLVM");
    require(
        emitted.text.find("@sao_io_write_v1") != std::string::npos,
        "LLVM must route string output through the versioned I/O adapter"
    );
    require(
        emitted.text.find("@sao_io_print_i32_v1") != std::string::npos,
        "LLVM must route integer output through the versioned I/O adapter"
    );
    require(
        emitted.text.find("@sao_trap_io") != std::string::npos,
        "LLVM must trap when the native stdout adapter reports failure"
    );

    const saofara::backend::NativeResult native =
        saofara::backend::run_native(module, portable_native_options());
    require(
        native.ok,
        "Native output builtin execution failed: " + native.error
    );
    require(
        native.exit_code == interpreted.exit_code,
        "Native and interpreter output programs must have equal exit status"
    );
    require(
        native.stdout_text == interpreter_host.output,
        "Native stdout must match interpreter stdout; native='" +
            native.stdout_text + "', interpreter='" + interpreter_host.output + "'"
    );
}

void test_native_io_adapter_failures_trap() {
    std::filesystem::path directory;
    std::error_code filesystem_error;
    std::random_device random;

    for (int attempt = 0; attempt < 32; ++attempt) {
        directory = std::filesystem::temp_directory_path() /
            ("saofara-io-failure-test-" + std::to_string(random()));
        if (std::filesystem::create_directory(directory, filesystem_error)) {
            break;
        }
        if (filesystem_error &&
            filesystem_error != std::errc::file_exists) {
            fail("Cannot create native I/O failure test directory: " +
                 filesystem_error.message());
        }
        filesystem_error.clear();
        directory.clear();
    }
    require(!directory.empty() && std::filesystem::exists(directory),
            "Native I/O failure test must create an isolated temporary directory");

    struct DirectoryCleanup {
        std::filesystem::path path;
        ~DirectoryCleanup() {
            std::error_code ignored;
            std::filesystem::remove_all(path, ignored);
        }
    } cleanup{directory};

    const std::filesystem::path adapter = directory / "failing_adapter.c";
    {
        std::ofstream output(adapter, std::ios::binary);
        require(static_cast<bool>(output),
                "Cannot create failing native I/O adapter source");
        output << R"SAO(#include <stdint.h>
int32_t sao_io_write_v1(const void *data, uint64_t length,
                        uint64_t *bytes_written) {
    (void)data;
    (void)length;
    if (bytes_written != 0) *bytes_written = 0;
    return 1;
}
int32_t sao_io_write_cstr_v1(const char *data) {
    (void)data;
    return 1;
}
int32_t sao_io_print_i32_v1(int32_t value) {
    (void)value;
    return 1;
}
)SAO";
        require(static_cast<bool>(output),
                "Cannot write failing native I/O adapter source");
    }

    saofara::backend::SandboxPolicy compile_policy;
    compile_policy.mode = saofara::backend::SandboxMode::Disabled;
    compile_policy.timeout = std::chrono::seconds(30);
    // Clang may spawn several helper processes while linking. Keep the test
    // runner limit high enough that the nested compiler is not starved.
    compile_policy.process_limit = 64;
    compile_policy.restrict_filesystem = false;
    compile_policy.filter_syscalls = false;

    saofara::backend::SandboxPolicy execute_policy;
    execute_policy.mode = saofara::backend::SandboxMode::Disabled;
    execute_policy.timeout = std::chrono::seconds(5);
    execute_policy.working_directory = directory;
    execute_policy.restrict_filesystem = false;
    execute_policy.filter_syscalls = false;

    const auto expect_failure_trap = [&](std::string_view source,
                                         const std::string& label) {
        const saofara::ir::Module module = lower_valid(source, label);
        const saofara::backend::EmitResult emitted =
            saofara::backend::emit_llvm(module);
        require(emitted.ok, "LLVM emission failed for " + label + ": " +
                            emitted.error);

        const std::filesystem::path ir_file = directory / (label + ".ll");
        const std::filesystem::path executable =
#if defined(_WIN32)
            directory / (label + ".exe");
#else
            directory / label;
#endif
        {
            std::ofstream output(ir_file, std::ios::binary);
            require(static_cast<bool>(output),
                    "Cannot create LLVM input for " + label);
            output << emitted.text;
            require(static_cast<bool>(output),
                    "Cannot write LLVM input for " + label);
        }

        const std::vector<std::string> compile_arguments{
            saofara::backend::clang_executable(),
            "-Wno-override-module",
            "-x", "ir", ir_file.string(),
            "-x", "c", adapter.string(),
            "-o", executable.string()
        };
        const saofara::backend::SandboxResult compiled =
            saofara::backend::run_sandboxed(
                compile_arguments, compile_policy
            );
        require(compiled.launched && !compiled.timed_out &&
                    !compiled.signaled && compiled.exit_code == 0,
                "Cannot link failing I/O adapter for " + label + ": " +
                    compiled.error);

        const saofara::backend::SandboxResult executed =
            saofara::backend::run_sandboxed(
                {executable.string()}, execute_policy
            );
        require(executed.launched && !executed.timed_out &&
                    !executed.signaled,
                "Failing I/O adapter did not execute normally for " + label +
                    ": " + executed.error);
        require(executed.exit_code == 1,
                "Native " + label +
                    " must trap with exit status 1 when its adapter fails; got " +
                    std::to_string(executed.exit_code));
    };

    expect_failure_trap(R"(
fn main() -> i32 {
    print("failure");
    return 0;
}
)", "print_failure");

    expect_failure_trap(R"(
fn main() -> i32 {
    println("failure");
    return 0;
}
)", "println_failure");

    expect_failure_trap(R"(
fn main() -> i32 {
    print_i32(42);
    return 0;
}
)", "print_i32_failure");
}

void test_native_overflow_trap() {
    require_native_exit(R"(
fn main() -> i32 {
    let maximum: i32 = 2147483647;
    let one: i32 = 1;
    return maximum + one;
}
)", 1, "native overflow trap");
}

void test_native_underflow_trap() {
    require_native_exit(R"(
fn main() -> i32 {
    let minimum: i32 = -2147483648;
    let one: i32 = 1;
    let result: i32 = minimum - one;
    return 0;
}
)", 1, "native underflow trap");
}

void test_native_division_trap() {
    require_native_exit(R"(
fn main() -> i32 {
    let zero: i32 = 0;
    return 1 / zero;
}
)", 1, "native division trap");
}

void test_native_signed_edge_cases() {
    require_native_exit(R"(
fn main() -> i32 {
    let minimum: i32 = -2147483648;
    let minus_one: i32 = -1;
    return minimum % minus_one;
}
)", 0, "native minimum remainder");

    require_native_exit(R"(
fn main() -> i32 {
    let minimum: i32 = -2147483648;
    let minus_one: i32 = -1;
    return minimum / minus_one;
}
)", 1, "native minimum division trap");
}

void test_native_small_and_unsigned_integers() {
    require_native_exit(R"(
fn main() -> i32 {
    let value: i8 = 42;
    if value == 42 {
        return 0;
    }
    return 1;
}
)", 0, "native i8 value");

    require_native_exit(R"(
fn main() -> i32 {
    let value: i8 = 127;
    let one: i8 = 1;
    let result: i8 = value + one;
    return 0;
}
)", 1, "native i8 overflow trap");

    require_native_exit(R"(
fn main() -> i32 {
    let value: u32 = 4294967295;
    let one: u32 = 1;
    let result: u32 = value + one;
    return 0;
}
)", 1, "native u32 overflow trap");

    require_native_exit(R"(
fn main() -> i32 {
    let value: u64 = 42;
    if value == 42 {
        return 0;
    }
    return 1;
}
)", 0, "native u64 value");
}

void test_native_large_integers() {
    require_native_exit(R"(
fn main() -> i32 {
    let value: i64 = 9223372036854775807;
    let one: i64 = 1;
    let result: i64 = value + one;
    return 0;
}
)", 1, "native i64 overflow trap");

    require_native_exit(R"(
fn main() -> i32 {
    let value: u64 = 18446744073709551615;
    let one: u64 = 1;
    let result: u64 = value + one;
    return 0;
}
)", 1, "native u64 overflow trap");
}

void test_native_boolean_and_unit() {
    require_native_exit(R"(
fn main() -> i32 {
    let flag: bool = !false;
    if flag && true {
        return 0;
    }
    return 1;
}
)", 0, "native boolean logic");

    require_native_exit(R"(
fn main() {
}
)", 0, "native unit main");
}

void test_native_global_string() {
    require_native_exit(R"(
let greeting: str = "hello";

fn main() -> i32 {
    if greeting == "hello" {
        return 0;
    }
    return 1;
}
)", 0, "native global string");
}

void test_native_f32() {
    require_native_exit(R"(
fn main() -> i32 {
    let value: f32 = 1.25;
    let other: f32 = 2.5;
    if value + other == 3.75 {
        return 0;
    }
    return 1;
}
)", 0, "native f32");
}

void test_native_f32_nan() {
    require_native_exit(R"(
fn is_nan(value: f32) -> bool {
    return value == value;
}

fn main() -> i32 {
    let zero: f32 = 0.0;
    let value: f32 = zero / zero;
    if is_nan(value) {
        return 1;
    }
    return 0;
}
)", 0, "native f32 NaN");
}

void test_native_contracts() {
    require_native_exit(R"(
fn checked(x: i32) -> i32
    requires x > 0;
    ensures result == x;
{
    return x;
}

fn main() -> i32 {
    return checked(9) - 9;
}
)", 0, "native satisfied contracts");

    require_native_exit(R"(
fn checked(x: i32) -> i32
    requires x > 0;
{
    return x;
}

fn main() -> i32 {
    return checked(0);
}
)", 1, "native precondition trap");

    require_native_exit(R"(
fn broken(x: i32) -> i32
    ensures result == x;
{
    return x + 1;
}

fn main() -> i32 {
    return broken(3);
}
)", 1, "native postcondition trap");
}

void test_native_borrows() {
    require_native_matches_interpreter(R"(
fn same(left: &str, right: &str) -> bool {
    return left == right;
}

fn main() -> i32 {
    let mut owner: str = "sao";

    {
        let view: &str = &owner;
        if !same(view, "sao") || view != "sao" {
            return 1;
        }
    }

    owner = "fara";

    {
        let view: &str = &owner;
        if view != "fara" {
            return 1;
        }
    }

    let moved: str = move owner;
    if moved == "fara" {
        return 0;
    }

    return 1;
}
)", "native immutable borrows");
}

void test_native_tuples() {
    require_native_matches_interpreter(R"(
fn swap(pair: (i32, i32)) -> (i32, i32) {
    return (pair.1, pair.0);
}

fn main() -> i32 {
    let pair: (i32, i32) = (20, 22);
    let swapped: (i32, i32) = swap(pair);
    let nested: ((i32, i32), i32) = (swapped, 5);
    return nested.0.0 + nested.0.1 + nested.1 - 5;
}
)", "native tuple values");

    require_native_matches_interpreter(R"(
fn main() -> i32 {
    let mut pair: (i32, i32) = (1, 2);
    let mut count: i32 = 0;
    while count < 3 {
        pair = (pair.1, pair.0);
        count = count + 1;
    }
    return pair.0 * 10 + pair.1;
}
)", "native tuple loop");
}

void test_native_arrays() {
    require_native_matches_interpreter(R"(
fn sum(values: [i32; 4]) -> i32 {
    let mut index: i32 = 0;
    let mut total: i32 = 0;
    while index < 4 {
        total = total + values[index];
        index = index + 1;
    }
    return total;
}

fn main() -> i32 {
    let values: [i32; 4] = [10, 11, 12, 9];
    return sum(values);
}
)", "native/interpreter arrays");

    require_native_matches_interpreter(R"(
fn main() -> i32 {
    let matrix: [[i32; 2]; 2] = [[1, 2], [20, 20]];
    let pair: ([i32; 2], i32) = ([10, 10], 2);
    return matrix[1][0] + pair.0[1] + pair.1;
}
)", "native/interpreter nested arrays");

    require_native_matches_interpreter(R"(
fn main() -> i32 {
    let values: [i32; 2] = [1, 2];
    let index: i32 = 2;
    return values[index];
}
)", "native/interpreter array out of bounds");

    require_native_matches_interpreter(R"(
fn bounded(values: [i32; 2]) -> [i32; 2]
    ensures result[0] <= result[1];
{
    return values;
}

fn main() -> i32 {
    return bounded([20, 22])[1];
}
)", "native/interpreter array contract");

    const saofara::backend::EmitResult emitted =
        saofara::backend::emit_llvm(lower_valid(R"(
fn main() -> i32 {
    let values: [i32; 2] = [20, 22];
    return values[0] + values[1];
}
)", "LLVM array emission"));

    require(emitted.ok, "LLVM array emission must succeed");
    require(emitted.text.find("[2 x i32]") != std::string::npos,
            "LLVM output must contain fixed-size array types");
    require(emitted.text.find("@sao_array_load_0") != std::string::npos,
            "LLVM output must contain a bounds-checked load helper");
}

std::size_t temporary_directory_count() {
    std::error_code code;
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path(code);

    if (code) {
        return 0;
    }

    std::size_t count = 0;

    for (std::filesystem::directory_iterator iterator(directory, code);
         !code && iterator != std::filesystem::directory_iterator();
         iterator.increment(code)) {
        const std::string name = iterator->path().filename().string();

        if (name.rfind("saofara-native-", 0) == 0) {
            ++count;
        }
    }

    return count;
}

void test_native_exit_codes_and_cleanup() {
    const std::size_t before = temporary_directory_count();

    require_native_exit(R"(
fn main() -> i32 {
    return 127;
}
)", 127, "native exit status 127");

    require_native_exit(R"(
fn main() -> i32 {
    return 128;
}
)", 128, "native exit status 128");

    const std::size_t after = temporary_directory_count();
    require(after == before,
            "Native execution must remove its temporary directory");
}

void test_native_object_output() {
    const std::filesystem::path output =
        std::filesystem::temp_directory_path() / "saofara-backend-test.o";
    std::string error;
    const bool ok = saofara::backend::emit_object(
        lower_valid(R"(
fn main() -> i32 {
    return 0;
}
)", "native object"),
        output.string(),
        error
    );

    require(ok, "Object emission failed: " + error);
    require(std::filesystem::exists(output),
            "Object emission must create a file");
    require(std::filesystem::file_size(output) > 0,
            "Object emission must create a non-empty file");

    std::error_code ignored;
    std::filesystem::remove(output, ignored);
}

void test_native_timeout() {
    saofara::backend::NativeExecutionOptions options =
        portable_native_options();
    options.timeout = std::chrono::milliseconds(100);
    options.termination_grace = std::chrono::milliseconds(50);
    options.cpu_time_limit = std::chrono::seconds(2);
    options.memory_limit_bytes = 128ULL * 1024ULL * 1024ULL;

    const saofara::backend::NativeResult result =
        saofara::backend::run_native(
            lower_valid(R"(
fn main() -> i32 {
    while true {
    }
    return 0;
}
)", "native timeout"),
            options
        );

    require(!result.ok, "Timed native execution must fail.");
    require(result.timed_out, "Timed native execution must report a timeout.");
    require(
        result.error.find("timed out") != std::string::npos,
        "Timeout error must be explicit: " + result.error
    );
}

void test_native_memory_limit() {
#if defined(__linux__)
    saofara::backend::NativeExecutionOptions options =
        portable_native_options();
    options.memory_limit_bytes = 1ULL * 1024ULL * 1024ULL;

    const saofara::backend::NativeResult result =
        saofara::backend::run_native(
            lower_valid(R"(
fn main() -> i32 {
    return 0;
}
)", "native memory limit"),
            options
        );

    require(
        !result.ok,
        "A native process must not start beyond an impossible address-space "
        "limit."
    );
    require(
        result.error.find("memory") != std::string::npos ||
            result.error.find("Cannot allocate memory") != std::string::npos ||
            result.error.find("cannot start") != std::string::npos,
        "Native memory failure must be explicit: " + result.error
    );
#endif
}

void test_native_rejects_invalid_timeout() {
    saofara::backend::NativeExecutionOptions options;
    options.timeout = std::chrono::milliseconds(0);

    const saofara::backend::NativeResult result =
        saofara::backend::run_native(
            lower_valid(R"(
fn main() -> i32 {
    return 0;
}
)", "native invalid timeout"),
            options
        );

    require(!result.ok, "A zero native timeout must be rejected.");
    require(
        result.error.find("positive") != std::string::npos,
        "Invalid timeout error must be explicit: " + result.error
    );
}

void test_native_output_path_with_special_characters() {
    const std::filesystem::path marker =
        std::filesystem::current_path() / "saofara-injected-marker";
    const std::filesystem::path output =
        std::filesystem::temp_directory_path() /
        "saofara';touch saofara-injected-marker;'.o";

    std::error_code ignored;
    std::filesystem::remove(marker, ignored);
    std::filesystem::remove(output, ignored);

    std::string error;
    const bool ok = saofara::backend::emit_object(
        lower_valid(R"(
fn main() -> i32 {
    return 0;
}
)", "native special output path"),
        output.string(),
        error
    );

    require(ok, "Object emission with a special path failed: " + error);
    require(
        std::filesystem::exists(output),
        "Object emission must handle spaces, quotes and semicolons in paths."
    );
    require(
        !std::filesystem::exists(marker),
        "Object emission must not interpret output paths through a shell."
    );

    std::filesystem::remove(output, ignored);
    std::filesystem::remove(marker, ignored);
}

void test_native_numeric_casts() {
    const saofara::backend::EmitResult cast_ir =
        saofara::backend::emit_llvm(lower_valid(R"(
fn convert(value: i32) -> i8 { return value as i8; }
fn main() -> i32 { return convert(42) as i32; }
)", "numeric conversion trap diagnostic emission"));
    require(cast_ir.ok, "Numeric conversion LLVM emission must succeed.");
    require(
        cast_ir.text.find("sao_trap_numeric_conversion") != std::string::npos,
        "Numeric casts must use their dedicated runtime trap."
    );
    require(
        cast_ir.text.find("SAO-NUM-008: checked numeric conversion failed") !=
            std::string::npos,
        "Native numeric cast traps must expose SAO-NUM-008."
    );
    require_native_matches_interpreter(R"(
fn widen(value: i8) -> i32 { return value as i32; }
fn main() -> i32 { return widen(42); }
)", "native signed integer widening");

    require_native_matches_interpreter(R"(
fn narrow(value: i32) -> i8 { return value as i8; }
fn main() -> i32 { return narrow(42) as i32; }
)", "native checked integer narrowing");

    require_native_matches_interpreter(R"(
fn convert(value: i32) -> u32 { return value as u32; }
fn main() -> i32 { return convert(7) as i32; }
)", "native signed to unsigned conversion");

    require_native_matches_interpreter(R"(
fn convert(value: i64) -> f32 { return value as f32; }
fn main() -> i32 {
    let value: f32 = convert(16777217);
    if value == 16777216.0 { return 13; }
    return 0;
}
)", "native integer to floating conversion");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> i32 { return value as i32; }
fn main() -> i32 {
    if convert(-3.9) == -3 { return 0; }
    return 1;
}
)", "native floating to integer truncation");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> i8 { return value as i8; }
fn main() -> i32 {
    if convert(-128.9) == -128 { return 0; }
    return 1;
}
)", "native signed float cast truncates before lower-bound check");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> i64 { return value as i64; }
fn main() -> i32 {
    if convert(-9223372036854775808.0) < 0 { return 19; }
    return 0;
}
)", "native exact signed 64-bit float lower boundary");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> u32 { return value as u32; }
fn main() -> i32 { return convert(-0.5) as i32; }
)", "native negative float to unsigned trap");

    require_native_matches_interpreter(R"(
fn convert(value: i32) -> i8 { return value as i8; }
fn main() -> i32 { return convert(128) as i32; }
)", "native checked integer overflow");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> i32 { return value as i32; }
fn main() -> i32 { return convert(2147483648.0); }
)", "native checked float-to-integer overflow");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let result: f32 = convert(1.5);
    if result == 1.5 { return 17; }
    return 0;
}
)", "native checked float narrowing");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let zero: f64 = 0.0;
    let positive_infinity: f64 = 1.0 / zero;
    if convert(positive_infinity) > 0.0 { return 0; }
    return 1;
}
)", "native f64 to f32 preserves positive infinity");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let zero: f64 = 0.0;
    let negative_infinity: f64 = 0.0 - (1.0 / zero);
    if convert(negative_infinity) < 0.0 { return 0; }
    return 1;
}
)", "native f64 to f32 preserves negative infinity");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let zero: f64 = 0.0;
    let not_a_number: f64 = zero / zero;
    let result: f32 = convert(not_a_number);
    if result != result { return 0; }
    return 1;
}
)", "native f64 to f32 preserves NaN");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let mut value: f64 = 1.0;
    let mut index: i32 = 0;
    while index < 128 {
        value = value * 2.0;
        index = index + 1;
    }
    return convert(value) as i32;
}
)", "native finite f64 to f32 overflow traps");

    require_native_matches_interpreter(R"(
fn convert(value: u8) -> u32 { return value as u32; }
fn main() -> i32 { return convert(200) as i32; }
)", "native unsigned integer widening");

    require_native_matches_interpreter(R"(
fn convert(value: u32) -> u8 { return value as u8; }
fn main() -> i32 { return convert(255) as i32; }
)", "native unsigned integer narrowing at maximum");

    require_native_matches_interpreter(R"(
fn convert(value: u32) -> u8 { return value as u8; }
fn main() -> i32 { return convert(256) as i32; }
)", "native unsigned integer narrowing overflow");

    require_native_matches_interpreter(R"(
fn convert(value: i64) -> u64 { return value as u64; }
fn main() -> i32 { return convert(-1) as i32; }
)", "native negative signed-to-unsigned 64-bit conversion traps");

    require_native_matches_interpreter(R"(
fn convert(value: u32) -> i32 { return value as i32; }
fn main() -> i32 { return convert(123); }
)", "native unsigned-to-signed conversion");

    require_native_matches_interpreter(R"(
fn convert(value: f32) -> f64 { return value as f64; }
fn main() -> i32 {
    let result: f64 = convert(1.25);
    if result == 1.25 { return 0; }
    return 1;
}
)", "native f32 to f64 exact widening");

    require_native_matches_interpreter(R"(
fn convert(value: f32) -> i32 { return value as i32; }
fn main() -> i32 {
    if convert(-3.75) == -3 { return 0; }
    return 1;
}
)", "native f32 to integer truncation");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> i32 { return value as i32; }
fn main() -> i32 {
    let zero: f64 = 0.0;
    return convert(zero / zero);
}
)", "native NaN to integer traps");

    require_native_matches_interpreter(R"(
fn convert(value: f64) -> i32 { return value as i32; }
fn main() -> i32 {
    let zero: f64 = 0.0;
    return convert(1.0 / zero);
}
)", "native infinity to integer traps");

}
void test_llvm_rejects_invalid_ir() {
    saofara::ir::Module module = lower_valid(R"(
fn main() -> i32 {
    return 0;
}
)", "invalid LLVM input");
    module.functions.front().blocks.front().terminator.value = 999;

    const saofara::backend::EmitResult emitted =
        saofara::backend::emit_llvm(module);

    require(!emitted.ok, "LLVM emission must reject invalid IR.");
    require(
        emitted.error.find("invalid SAO-IR") != std::string::npos,
        "LLVM rejection must identify invalid SAO-IR: " + emitted.error
    );
}

} // namespace

int main() {
    test_llvm_emission_shape();
    test_native_matches_interpreter();
    test_llvm_payload_free_enum_emission();
    test_llvm_payload_enum_emission();
    test_native_enums_and_match();
    test_native_enum_globals();
    test_native_nested_enum_patterns();
    test_native_arithmetic_and_calls();
    test_native_control_flow();
    test_native_else_if();
    test_native_globals();
    test_native_short_circuit();
    test_native_floats();
    test_native_strings();
    test_native_output_builtins();
    test_native_io_adapter_failures_trap();
    test_native_overflow_trap();
    test_native_underflow_trap();
    test_native_division_trap();
    test_native_signed_edge_cases();
    test_native_small_and_unsigned_integers();
    test_native_large_integers();
    test_native_boolean_and_unit();
    test_native_global_string();
    test_native_f32();
    test_native_f32_nan();
    test_native_contracts();
    test_native_borrows();
    test_native_tuples();
    test_native_arrays();
    test_native_exit_codes_and_cleanup();
    test_native_object_output();
    test_native_timeout();
    test_native_memory_limit();
    test_native_rejects_invalid_timeout();
    test_native_output_path_with_special_characters();
    test_native_numeric_casts();
    test_llvm_rejects_invalid_ir();

    std::cout << "[PASS] LLVM backend tests\n";
    return EXIT_SUCCESS;
}
