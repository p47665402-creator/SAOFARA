#include "../support/test_support.hpp"

#include "saofara/diagnostics/diagnostic.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

void fail(const std::string& message) {
    std::cerr << "[FAIL] " << message << '\n';
    std::exit(EXIT_FAILURE);
}

void print_diagnostics(const test_support::Compilation& compilation) {
    for (const auto& diagnostic : compilation.diagnostics) {
        std::cerr << "  " << diagnostic.code << ": "
                  << diagnostic.message << '\n';
    }
}

int run_source(std::string_view source, const std::string& label) {
    auto compilation = test_support::compile_source(std::string(source));

    if (compilation.has_errors() || !compilation.program) {
        std::cerr << "Compilation diagnostics for " << label << ":\n";
        print_diagnostics(compilation);
        fail("Expected executable program: " + label);
    }

    auto result = test_support::run(*compilation.program);

    if (!result.ok) {
        std::cerr << "Runtime diagnostics for " << label << ":\n";

        for (const auto& diagnostic : result.diagnostics) {
            std::cerr << "  " << diagnostic.code << ": "
                      << diagnostic.message << '\n';
        }

        fail("Unexpected runtime failure: " + label);
    }

    return result.exit_code;
}

void expect_exit(
    std::string_view source,
    int expected,
    const std::string& label
) {
    const int actual = run_source(source, label);

    if (actual != expected) {
        fail(
            label + ": expected exit code " + std::to_string(expected) +
            ", got " + std::to_string(actual)
        );
    }
}

void expect_runtime_error(
    std::string_view source,
    std::string_view code,
    const std::string& label
) {
    auto compilation = test_support::compile_source(std::string(source));

    if (compilation.has_errors() || !compilation.program) {
        std::cerr << "Compilation diagnostics for " << label << ":\n";
        print_diagnostics(compilation);
        fail("Expected runtime failure, but compilation failed: " + label);
    }

    auto result = test_support::run(*compilation.program);

    if (result.ok) {
        fail("Expected runtime failure: " + label);
    }

    bool found = false;

    for (const auto& diagnostic : result.diagnostics) {
        if (diagnostic.code == code) {
            found = true;
        }
    }

    if (!found) {
        std::cerr << "Runtime diagnostics for " << label << ":\n";

        for (const auto& diagnostic : result.diagnostics) {
            std::cerr << "  " << diagnostic.code << ": "
                      << diagnostic.message << '\n';
        }

        fail("Missing runtime diagnostic " + std::string(code) + ": " + label);
    }
}

class CaptureIoHost final : public saofara::runtime::IoHost {
public:
    saofara::runtime::IoReadResult read_line(std::size_t) override {
        return {saofara::runtime::IoStatus::EndOfFile, {}, {}};
    }

    saofara::runtime::IoWriteResult write(
        saofara::runtime::IoStream stream,
        std::string_view bytes
    ) override {
        if (fail_writes) {
            return {saofara::runtime::IoStatus::Error, 0, "test write failure"};
        }
        if (stream != saofara::runtime::IoStream::Stdout) {
            return {saofara::runtime::IoStatus::Error, 0, "unexpected stream"};
        }
        output.append(bytes.data(), bytes.size());
        return {saofara::runtime::IoStatus::Success, bytes.size(), {}};
    }

    std::string output;
    bool fail_writes = false;
};

void test_output_builtins() {
    auto compilation = test_support::compile_source(R"(
fn main() -> i32 {
    let message: str = "SAOFARA";
    print("Hello ");
    print(&message);
    println("!");
    print_i32(-2048);
    return 0;
}
)", "output-builtins.sao");

    if (compilation.has_errors() || !compilation.program) {
        print_diagnostics(compilation);
        fail("Output builtins must pass semantic analysis");
    }

    CaptureIoHost host;
    const auto result = test_support::run(
        *compilation.program, "output-builtins.sao", &host
    );
    if (!result.ok || result.exit_code != 0) {
        fail("Output builtins must execute successfully with an injected host");
    }
    if (host.output != "Hello SAOFARA!\n-2048") {
        fail("Output builtins must preserve text, newline and signed decimal formatting");
    }

    CaptureIoHost failing_host;
    failing_host.fail_writes = true;
    const auto failed = test_support::run(
        *compilation.program, "output-builtins.sao", &failing_host
    );
    if (failed.ok || failed.diagnostics.size() != 1 ||
        failed.diagnostics.front().code != "SAO-IO-001") {
        fail("Output host failures must report SAO-IO-001");
    }

    const auto missing_host = test_support::run(
        *compilation.program, "output-builtins-no-host.sao"
    );
    if (missing_host.ok || missing_host.diagnostics.size() != 1 ||
        missing_host.diagnostics.front().code != "SAO-IO-001") {
        fail("Output builtins without a host must fail with SAO-IO-001");
    }
}

void test_output_builtin_signatures() {
    auto wrong_string = test_support::compile_source(
        "fn main() { print(42); }", "bad-print.sao"
    );
    if (!wrong_string.has_errors()) {
        fail("print must reject non-string arguments");
    }

    auto wrong_integer = test_support::compile_source(
        "fn main() { print_i32(42u32); }", "bad-print-i32.sao"
    );
    if (!wrong_integer.has_errors()) {
        fail("print_i32 must require exactly i32");
    }

    auto wrong_arity = test_support::compile_source(
        "fn main() { println(); }", "bad-println-arity.sao"
    );
    if (!wrong_arity.has_errors()) {
        fail("println must reject an invalid argument count");
    }
}


void test_independent_io_hosts_for_same_program() {
    auto compilation = test_support::compile_source(R"(
fn main() -> i32 {
    println("independent host");
    return 0;
}
)", "independent-io-hosts.sao");

    if (compilation.has_errors() || !compilation.program) {
        print_diagnostics(compilation);
        fail("Expected independent-host program to compile");
    }

    CaptureIoHost first_host;
    CaptureIoHost second_host;
    saofara::runtime::Interpreter first_interpreter(
        *compilation.program, "independent-io-hosts.sao", &first_host
    );
    saofara::runtime::Interpreter second_interpreter(
        *compilation.program, "independent-io-hosts.sao", &second_host
    );

    const auto first = first_interpreter.run();
    const auto second = second_interpreter.run();

    if (!first.ok || !second.ok || first.exit_code != 0 ||
        second.exit_code != 0) {
        fail("Independent interpreter instances must both run successfully");
    }
    if (first_host.output != "independent host\\n" ||
        second_host.output != "independent host\\n") {
        fail("Each interpreter must write only to its own injected host");
    }
}

void test_interpreter_reuse() {
    auto compilation = test_support::compile_source(R"(
let mut counter: i32 = 0;
fn main() -> i32 {
    counter = counter + 1;
    return counter;
}
)", "interpreter-reuse.sao");

    if (compilation.has_errors() || !compilation.program) {
        print_diagnostics(compilation);
        fail("Expected reusable interpreter program to compile");
    }

    saofara::runtime::Interpreter interpreter(
        *compilation.program,
        "interpreter-reuse.sao"
    );

    const auto first = interpreter.run();
    const auto second = interpreter.run();

    if (!first.ok || !second.ok) {
        fail("Repeated interpreter runs should both succeed");
    }

    if (first.exit_code != 1 || second.exit_code != 1) {
        fail(
            "Repeated interpreter runs must reset globals; expected 1 and 1, got " +
            std::to_string(first.exit_code) + " and " +
            std::to_string(second.exit_code)
        );
    }
}

void test_interpreter_reuse_after_failure() {
    auto compilation = test_support::compile_source(R"(
let mut counter: i32 = 0;
fn main() -> i32 {
    counter = counter + 1;
    if counter == 1 {
        let zero: i32 = 0;
        return 1 / zero;
    }
    return counter;
}
)", "interpreter-reuse-after-failure.sao");

    if (compilation.has_errors() || !compilation.program) {
        print_diagnostics(compilation);
        fail("Expected runtime-failure reuse program to compile");
    }

    saofara::runtime::Interpreter interpreter(
        *compilation.program,
        "interpreter-reuse-after-failure.sao"
    );

    const auto first = interpreter.run();
    const auto second = interpreter.run();

    if (first.ok || second.ok) {
        fail("Both repeated runs must preserve the deterministic runtime trap");
    }

    if (first.diagnostics.size() != 1 || second.diagnostics.size() != 1 ||
        first.diagnostics.front().code != "SAO-NUM-003" ||
        second.diagnostics.front().code != "SAO-NUM-003") {
        fail("A failed run must leave the interpreter reusable without stale state");
    }
}

void test_reference_write_guards() {
    auto immutable_borrow = test_support::compile_source(R"(
fn main() -> i32 {
    let mut original: str = "before";
    let mut alias: &str = &original;
    alias = "after";
    return 0;
}
)", "immutable-reference-assignment.sao");

    if (!immutable_borrow.has_errors()) {
        fail("Immutable reference reassignment must be rejected statically");
    }

    bool immutable_reassignment_diagnostic = false;
    for (const auto& diagnostic : immutable_borrow.diagnostics) {
        if (diagnostic.code == "SAO-OWN-012") {
            immutable_reassignment_diagnostic = true;
        }
    }
    if (!immutable_reassignment_diagnostic) {
        print_diagnostics(immutable_borrow);
        fail("Immutable reference reassignment must report SAO-OWN-012");
    }

    expect_exit(R"(
fn main() -> i32 {
    let mut original: str = "before";
    let mut alias: &mut str = &mut original;
    alias = "after";
    if original == "after" { return 1; }
    return 0;
}
)",
        1,
        "mutable string reference assignment"
    );
}

void test_arithmetic() {
    expect_exit(
        "fn main() -> i32 { return 1 + 2 * 3; }",
        7,
        "precedence"
    );

    expect_exit(R"(
fn main() -> i32 {
    let a: i32 = -7 / 2;
    let b: i32 = -7 % 3;
    let c: i32 = 7 % -3;
    if a == -3 && b == -1 && c == 1 {
        return 9;
    }
    return 0;
}
)",
        9,
        "truncating division and remainder"
    );

    expect_exit(R"(
fn main() -> i32 {
    let max: u64 = 18446744073709551615;
    let min: i64 = -9223372036854775808;
    if max > 0 && min < 0 {
        return 3;
    }
    return 0;
}
)",
        3,
        "integer boundaries"
    );
}

void test_contextual_literals() {
    expect_exit(R"(
fn main() -> i32 {
    let wide: i64 = 1;
    let maximum: u64 = 18446744073709551615;
    if wide == 9223372036854775807 {
        return 1;
    }
    let sum: i64 = 4294967296 + wide;
    if maximum == 18446744073709551615 {
        if sum == 4294967297 {
            return 3;
        }
    }
    return 0;
}
)",
        3,
        "wide contextual literals"
    );

    expect_exit(R"(
fn main() -> i32 {
    let small: i8 = 1;
    let single: i8 = 2;
    let real: f32 = 1.0;
    if small == -1 {
        return 1;
    }
    if single == 1 + 1 {
        return 7;
    }
    if real == -1.0 {
        return 9;
    }
    return 0;
}
)",
        7,
        "contextual literal expressions"
    );
}

void test_floating_point() {
    expect_exit(R"(
fn main() -> i32 {
    let nan: f64 = 0.0 / 0.0;
    if nan == nan {
        return 1;
    }
    if nan != nan {
        return 7;
    }
    return 3;
}
)",
        7,
        "NaN comparisons"
    );

    expect_exit(R"(
fn main() -> i32 {
    let value: f32 = 16777217.0;
    if value == 16777216.0 {
        return 6;
    }
    return 0;
}
)",
        6,
        "f32 literal rounding"
    );

    expect_exit(R"(
fn main() -> i32 {
    let zero: f64 = 0.0;
    let infinity: f64 = 1.0 / zero;
    if infinity > 0.0 {
        return 2;
    }
    return 0;
}
)",
        2,
        "floating-point division by zero"
    );

    expect_exit(R"(
fn main() -> i32 {
    let negative_zero: f64 = -0.0;
    if negative_zero == 0.0 && 1.0 / negative_zero < 0.0 {
        return 5;
    }
    return 0;
}
)",
        5,
        "signed zero"
    );

    expect_exit(R"(
fn main() -> i32 {
    if true == true && false != true {
        return 8;
    }
    return 0;
}
)",
        8,
        "boolean equality"
    );

    expect_exit(R"(
fn main() -> i32 {
    let a: f64 = 1.5;
    let b: f64 = 2.0;
    if a + b == 3.5 && a * b == 3.0 {
        return 4;
    }
    return 0;
}
)",
        4,
        "floating-point arithmetic"
    );
}


void test_runtime_numeric_conversions() {
    expect_exit(R"(
fn widen(value: i8) -> i32 { return value as i32; }
fn main() -> i32 { return widen(42); }
)", 42, "runtime signed integer widening");

    expect_exit(R"(
fn narrow(value: i32) -> i8 { return value as i8; }
fn main() -> i32 { return narrow(42) as i32; }
)", 42, "runtime checked integer narrowing");

    expect_exit(R"(
fn to_float(value: i64) -> f32 { return value as f32; }
fn main() -> i32 {
    let rounded: f32 = to_float(16777217);
    if rounded == 16777216.0 { return 7; }
    return 0;
}
)", 7, "runtime integer to f32 rounding");

    expect_exit(R"(
fn to_integer(value: f64) -> i32 { return value as i32; }
fn main() -> i32 {
    if to_integer(3.9) == 3 && to_integer(-3.9) == -3 { return 8; }
    return 0;
}
)", 8, "runtime float truncation toward zero");

    expect_exit(R"(
fn narrow(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let single: f32 = narrow(1.5);
    let wide: f64 = single as f64;
    if wide == 1.5 { return 9; }
    return 0;
}
)", 9, "runtime float narrowing and widening");

    expect_runtime_error(R"(
fn convert(value: i32) -> u32 { return value as u32; }
fn main() -> i32 { return convert(-1) as i32; }
)", "SAO-NUM-008", "negative signed-to-unsigned conversion");

    expect_runtime_error(R"(
fn convert(value: i32) -> i8 { return value as i8; }
fn main() -> i32 { return convert(128) as i32; }
)", "SAO-NUM-008", "runtime integer narrowing overflow");

    expect_runtime_error(R"(
fn convert(value: f64) -> i32 { return value as i32; }
fn main() -> i32 { return convert(2147483648.0); }
)", "SAO-NUM-008", "runtime float-to-integer overflow");

    expect_runtime_error(R"(
fn convert(value: f64) -> u32 { return value as u32; }
fn main() -> i32 { return convert(-0.5) as i32; }
)", "SAO-NUM-008", "negative float-to-unsigned conversion");

    expect_runtime_error(R"(
fn convert(value: f64) -> i64 { return value as i64; }
fn main() -> i32 {
    let zero: f64 = 0.0;
    let nan: f64 = zero / zero;
    return convert(nan) as i32;
}
)", "SAO-NUM-008", "NaN-to-integer conversion");


    expect_exit(R"(
fn convert(value: u64) -> u64 { return value as u64; }
fn main() -> i32 {
    let converted: u64 = convert(18446744073709551615);
    if converted == 18446744073709551615 { return 10; }
    return 0;
}
)", 10, "runtime unsigned 64-bit identity conversion");

    expect_runtime_error(R"(
fn convert(value: u64) -> i64 { return value as i64; }
fn main() -> i32 { return convert(9223372036854775808) as i32; }
)", "SAO-NUM-008", "unsigned-to-signed runtime overflow");

    expect_runtime_error(R"(
fn convert(value: f64) -> i32 { return value as i32; }
fn main() -> i32 {
    let zero: f64 = 0.0;
    let infinity: f64 = 1.0 / zero;
    return convert(infinity);
}
)", "SAO-NUM-008", "infinity-to-integer conversion");

    expect_runtime_error(R"(
fn convert(value: f64) -> f32 { return value as f32; }
fn main() -> i32 {
    let huge: f64 = 400000000000000000000000000000000000000.0;
    return convert(huge) as i32;
}
)", "SAO-NUM-008", "finite float narrowing overflow");
}

void test_functions_and_recursion() {
    expect_exit(R"(
fn factorial(n: i32) -> i32 {
    if n <= 1 {
        return 1;
    } else {
        return n * factorial(n - 1);
    }
}
fn main() -> i32 { return factorial(5); }
)",
        120,
        "recursive factorial"
    );

    expect_exit(R"(
fn even(n: i32) -> bool {
    if n == 0 { return true; } else { return odd(n - 1); }
}
fn odd(n: i32) -> bool {
    if n == 0 { return false; } else { return even(n - 1); }
}
fn main() -> i32 {
    if even(10) && odd(7) {
        return 8;
    }
    return 0;
}
)",
        8,
        "mutual recursion"
    );

    expect_exit(R"(
fn greet() {
    return;
}
fn main() -> i32 {
    greet();
    return 5;
}
)",
        5,
        "unit function call"
    );
}

void test_control_flow_and_scopes() {
    expect_exit(
        "fn main() { return; }",
        0,
        "unit main"
    );

    expect_exit(
        "fn main() { }",
        0,
        "implicit unit main"
    );

    expect_exit(R"(
fn main() -> i32 {
    let mut count: i32 = 0;
    while count < 10 {
        count = count + 1;
    }
    return count;
}
)",
        10,
        "while loop"
    );

    expect_exit(R"(
fn main() -> i32 {
    let x: i32 = 1;
    {
        let x: i32 = 2;
        if x != 2 { return 0; }
    }
    return x + 10;
}
)",
        11,
        "block shadowing"
    );

    expect_exit(R"(
fn main() -> i32 {
    let mut x: i32 = 0;
    if true {
        x = 3;
    } else {
        x = 9;
    }
    return x;
}
)",
        3,
        "if else"
    );
}

void test_globals_and_strings() {
    expect_exit(R"(
fn one() -> i32 {
    return 1;
}
let first: i32 = one();
let second: i32 = first + 1;
fn main() -> i32 { return second; }
)",
        2,
        "global initializer order and calls"
    );

    expect_exit(R"(
let mut total: i32 = 10;
fn bump(x: i32) -> i32 {
    total = total + x;
    return total;
}
fn main() -> i32 { return bump(5); }
)",
        15,
        "mutable global"
    );

    expect_exit(R"(
let prefix: str = "SAO";
fn main() -> i32 {
    let name: str = "FARA";
    if prefix == "SAO" && name != "OTHER" {
        return 4;
    }
    return 0;
}
)",
        4,
        "string equality"
    );

    expect_exit(R"(
fn main() -> i32 {
    let escaped: str = "line\n\t\"quoted\"";
    if escaped == "line\n\t\"quoted\"" {
        return 6;
    }
    return 0;
}
)",
        6,
        "string escape decoding"
    );
}

void test_short_circuit() {
    expect_exit(R"(
fn boom(value: i32) -> bool {
    return 10 / value > 0;
}
fn main() -> i32 {
    let zero: i32 = 0;
    if false && boom(zero) {
        return 1;
    }
    if true || boom(zero) {
        return 7;
    }
    return 0;
}
)",
        7,
        "logical short-circuit"
    );
}

void test_runtime_traps() {
    expect_runtime_error(
        "fn helper() { return; }",
        "SAO-RUN-003",
        "missing main"
    );

    expect_runtime_error(R"(
fn overflow() -> i32 {
    let x: i8 = 127;
    let y: i8 = 1;
    let z: i8 = x + y;
    return 0;
}
fn main() -> i32 { return overflow(); }
)",
        "SAO-NUM-001",
        "runtime signed overflow"
    );

    expect_runtime_error(R"(
fn divide(value: i32) -> i32 {
    return 10 / value;
}
fn main() -> i32 {
    let zero: i32 = 0;
    return divide(zero);
}
)",
        "SAO-NUM-003",
        "runtime division by zero"
    );

    expect_runtime_error(R"(
fn remainder(value: i32) -> i32 {
    return 10 % value;
}
fn main() -> i32 {
    let zero: i32 = 0;
    return remainder(zero);
}
)",
        "SAO-NUM-004",
        "runtime remainder by zero"
    );

    expect_runtime_error(R"(
fn overflow() -> i32 {
    let x: i8 = 100;
    let y: i8 = 2;
    let z: i8 = x * y;
    return 0;
}
fn main() -> i32 { return overflow(); }
)",
        "SAO-NUM-001",
        "runtime multiplication overflow"
    );

    expect_runtime_error(R"(
fn underflow() -> i32 {
    let x: i8 = -128;
    let y: i8 = 1;
    let z: i8 = x - y;
    return 0;
}
fn main() -> i32 { return underflow(); }
)",
        "SAO-NUM-002",
        "runtime signed underflow"
    );

    expect_runtime_error(R"(
fn divide_min() -> i32 {
    let minimum: i32 = -2147483648;
    let minus_one: i32 = -1;
    return minimum / minus_one;
}
fn main() -> i32 { return divide_min(); }
)",
        "SAO-NUM-001",
        "runtime minimum divided by minus one"
    );

    expect_runtime_error(R"(
fn read_later() -> i32 {
    return later;
}
let first: i32 = read_later();
let later: i32 = 5;
fn main() -> i32 { return first; }
)",
        "SAO-RUN-004",
        "read of uninitialized global"
    );

    expect_exit(R"(
fn down(n: i32) -> i32 {
    if n == 0 {
        return 0;
    }
    return down(n - 1);
}
fn main() -> i32 { return down(400); }
)",
        0,
        "deep recursion within the call depth limit"
    );

    expect_runtime_error(R"(
fn down(n: i32) -> i32 {
    if n == 0 {
        return 0;
    }
    return down(n - 1);
}
fn main() -> i32 { return down(2000); }
)",
        "SAO-RUN-001",
        "call depth limit"
    );
}

void test_else_if_runtime() {
    expect_exit(R"(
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
)", 42, "else-if selects the first true branch");

    expect_exit(R"(
fn main() -> i32 {
    let mut selected: i32 = 0;
    if true {
        selected = 42;
    } else if true {
        selected = 99;
    } else {
        selected = 100;
    }
    return selected;
}
)", 42, "else-if does not execute later branches after a match");
}

void test_tuples() {
    expect_exit(R"(
fn swap(pair: (i32, i32)) -> (i32, i32) {
    return (pair.1, pair.0);
}

fn choose(flag: bool) -> (i32, i32) {
    if flag {
        return (0, 0);
    }
    return (1, 1);
}

fn main() -> i32 {
    let pair: (i32, i32) = (20, 22);
    let swapped: (i32, i32) = swap(pair);
    let nested: ((i32, i32), i32) = (swapped, 5);
    let chosen: (i32, i32) = choose(true);
    let mut total: i32 = 0;
    total = total + nested.0.0 + nested.0.1 + nested.1;
    total = total + chosen.0 + chosen.1 - 5;
    return total;
}
)", 42, "tuple values, parameters and returns");

    expect_exit(R"(
fn main() -> i32 {
    let mut pair: (i32, i32) = (1, 2);
    pair = (20, 22);
    return pair.0 + pair.1;
}
)", 42, "tuple reassignment");
}

void test_arrays() {
    expect_exit(R"(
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
)", 42, "array values, parameters and iteration");

    expect_exit(R"(
fn main() -> i32 {
    let matrix: [[i32; 2]; 2] = [[1, 2], [20, 20]];
    let pair: ([i32; 2], i32) = ([10, 10], 2);
    return matrix[1][0] + pair.0[1] + pair.1;
}
)", 32, "nested arrays and arrays inside tuples");

    expect_exit(R"(
fn main() -> i32 {
    let mut values: [i32; 2] = [1, 2];
    values = [20, 22];
    return values[0] + values[1];
}
)", 42, "array reassignment");

    expect_runtime_error(R"(
fn main() -> i32 {
    let values: [i32; 2] = [1, 2];
    let index: i32 = 2;
    return values[index];
}
)",
        "SAO-RUN-006",
        "array index out of bounds"
    );

    expect_runtime_error(R"(
fn main() -> i32 {
    let values: [i32; 2] = [1, 2];
    let index: i32 = 0 - 1;
    return values[index];
}
)",
        "SAO-RUN-006",
        "negative array index"
    );

    expect_exit(R"(
fn bounded(values: [i32; 2]) -> [i32; 2]
    ensures result[0] <= result[1];
{
    return values;
}

fn main() -> i32 {
    return bounded([20, 22])[1];
}
)", 22, "array contract postcondition");
}

void test_structs() {
    expect_exit(R"(
struct Point {
    x: i32,
    y: i32,
}

struct Path {
    start: Point,
    end: Point,
    weights: [i32; 2],
}

fn mirror(point: Point) -> Point {
    return Point { y: point.y, x: point.x };
}

fn swap(path: Path) -> Path {
    return Path {
        start: path.end,
        end: path.start,
        weights: [path.weights[1], path.weights[0]],
    };
}

fn main() -> i32 {
    let path: Path = Path {
        start: Point { x: 20, y: 2 },
        end: Point { x: 22, y: 1 },
        weights: [5, 6],
    };
    let mut current: Path = swap(path);
    let mut count: i32 = 0;
    while count < 2 {
        current = swap(current);
        count = count + 1;
    }
    let points: [Point; 2] = [current.start, mirror(current.end)];
    return points[0].x + points[0].y + points[1].x + points[1].y +
        current.weights[0] - current.weights[1] + 6;
}
)", 52, "nested structs, arrays and whole-struct reassignment");

    expect_exit(R"(
struct Point {
    x: i32,
    y: i32,
}

fn shifted(point: Point) -> Point
    requires point.x >= 0;
    ensures result.x == point.x + 1;
    ensures result.y == point.y;
{
    return Point { x: point.x + 1, y: point.y };
}

fn main() -> i32 {
    let pair: (Point, i32) = (Point { x: 20, y: 22 }, 1);
    return shifted(pair.0).x + shifted(pair.0).y - pair.1;
}
)", 42, "struct contracts and structs inside tuples");
}

void test_enums_and_match_runtime() {
    expect_exit(R"(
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
)", 78, "enum payload construction and exhaustive match");

    expect_exit(R"(
enum Inner {
    Wrapped(i32),
    None,
}

fn main() -> i32 {
    let value: Inner = Inner::Wrapped(42);
    return match value {
        Inner::Wrapped(number) => number,
        Inner::None => 0,
    };
}
)", 42, "enum binding pattern runtime");
}

void test_contracts() {
    expect_exit(R"(
fn checked(x: i32) -> i32
    requires x > 0;
    ensures result == x;
{
    return x;
}

fn main() -> i32 {
    return checked(7) - 7;
}
)", 0, "satisfied contracts");

    expect_runtime_error(R"(
fn checked(x: i32) -> i32
    requires x > 0;
{
    return x;
}

fn main() -> i32 {
    return checked(0);
}
)",
        "SAO-RUN-005",
        "precondition failure"
    );

    expect_runtime_error(R"(
fn broken(x: i32) -> i32
    ensures result == x;
{
    return x + 1;
}

fn main() -> i32 {
    return broken(3);
}
)",
        "SAO-RUN-005",
        "postcondition failure"
    );
}

} // namespace

int main() {
    test_output_builtins();
    test_output_builtin_signatures();
    test_independent_io_hosts_for_same_program();
    test_interpreter_reuse();
    test_interpreter_reuse_after_failure();
    test_reference_write_guards();
    test_arithmetic();
    test_contextual_literals();
    test_floating_point();
    test_runtime_numeric_conversions();
    test_functions_and_recursion();
    test_control_flow_and_scopes();
    test_else_if_runtime();
    test_globals_and_strings();
    test_short_circuit();
    test_runtime_traps();
    test_tuples();
    test_arrays();
    test_structs();
    test_enums_and_match_runtime();
    test_contracts();

    std::cout << "[PASS] interpreter tests\n";
    return EXIT_SUCCESS;
}
