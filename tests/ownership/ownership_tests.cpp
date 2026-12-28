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

void require(bool condition, const std::string& message) {
    if (!condition) {
        fail(message);
    }
}

void print_diagnostics(const test_support::Compilation& compilation) {
    for (const auto& diagnostic : compilation.diagnostics) {
        std::cerr << "  " << diagnostic.code << ": "
                  << diagnostic.message << '\n';
    }
}

void expect_valid(std::string_view source, const std::string& label) {
    auto compilation = test_support::compile_source(std::string(source));

    if (compilation.has_errors()) {
        std::cerr << "Compilation diagnostics for " << label << ":\n";
        print_diagnostics(compilation);
        fail("Expected valid ownership program: " + label);
    }

    require(compilation.program.has_value(),
            "Valid source must produce an AST: " + label);
}

void expect_invalid(
    std::string_view source,
    std::string_view code,
    const std::string& label
) {
    auto compilation = test_support::compile_source(std::string(source));

    if (!compilation.has_errors()) {
        fail("Expected ownership error: " + label);
    }

    if (!compilation.has_code(code)) {
        std::cerr << "Compilation diagnostics for " << label << ":\n";
        print_diagnostics(compilation);
        fail("Expected diagnostic " + std::string(code) + ": " + label);
    }
}

void expect_exit(
    std::string_view source,
    int expected,
    const std::string& label
) {
    auto compilation = test_support::compile_source(std::string(source));

    if (compilation.has_errors() || !compilation.program) {
        std::cerr << "Compilation diagnostics for " << label << ":\n";
        print_diagnostics(compilation);
        fail("Expected executable ownership program: " + label);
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

    if (result.exit_code != expected) {
        fail(
            label + ": expected exit code " + std::to_string(expected) +
            ", got " + std::to_string(result.exit_code)
        );
    }
}

void test_valid_moves() {
    expect_exit(R"(
fn take(s: str) -> i32 {
    if s == "sao" {
        return 1;
    }
    return 0;
}

fn pass(s: str) -> str {
    return move s;
}

fn main() -> i32 {
    let mut a: str = "sao";
    let b: str = move a;
    a = "fara";
    let c: str = pass(move b);
    let d: str = move c;

    if a == "fara" && d == "sao" {
        return take(move d) + 1;
    }

    return 0;
}
)", 2, "move through call and return");

    expect_exit(R"(
fn make() -> str {
    return "made";
}

fn main() -> i32 {
    let first: str = make();
    let second: str = "literal";

    if first == "made" && second == "literal" {
        return 0;
    }

    return 1;
}
)", 0, "fresh string values do not require move");

    expect_exit(R"(
let shared: str = "global";

fn main() -> i32 {
    if shared == "global" {
        return 0;
    }

    return 1;
}
)", 0, "global strings are readable");
}

void test_branch_and_loop_flow() {
    expect_valid(R"(
fn main() -> i32 {
    let flag: bool = true;
    let value: str = "x";

    if flag {
        let owned: str = move value;
        if owned != "x" {
            return 2;
        }
    } else {
        if value != "x" {
            return 3;
        }
    }

    return 0;
}
)", "branch-local move with read on the other path");

    expect_exit(R"(
fn main() -> i32 {
    let mut value: str = "x";
    let mut index: i32 = 0;

    while index < 2 {
        let owned: str = move value;

        if owned != "x" {
            return 1;
        }

        value = "x";
        index = index + 1;
    }

    if value == "x" {
        return 0;
    }

    return 2;
}
)", 0, "loop reinitializes moved value");

    expect_valid(R"(
fn main() -> i32 {
    let flag: bool = true;
    let value: str = "x";

    if flag {
        let first: str = move value;
        if first != "x" {
            return 1;
        }
    } else {
        let second: str = move value;
        if second != "x" {
            return 2;
        }
    }

    return 0;
}
)", "both branches move the same value");

    expect_valid(R"(
fn main() -> i32 {
    let value: str = "x";

    while value == "x" {
        let owned: str = move value;
        return 0;
    }

    return 1;
}
)", "returning loop body has no back-edge");

    expect_valid(R"(
fn main() -> i32 {
    let mut value: str = "x";

    while (move value) == "x" {
        value = "x";
    }

    return 0;
}
)", "loop condition move with reinitialization");

    expect_exit(R"(
fn main() -> i32 {
    let flag: bool = true;
    let mut value: str = "x";
    let owned: str = move value;

    if flag {
        value = "a";
    } else {
        value = "b";
    }

    if value == "a" {
        return 0;
    }

    return 1;
}
)", 0, "both branches reinitialize a moved value");
}

void test_use_after_move() {
    expect_invalid(R"(
fn main() -> i32 {
    let value: str = "x";
    let owned: str = move value;

    if value == "x" {
        return 1;
    }

    return 0;
}
)", saofara::diagnostics::ownership_codes::use_after_move,
        "read after move");

    expect_invalid(R"(
fn main() -> i32 {
    let value: str = "x";
    let first: str = move value;
    let second: str = move value;

    return 0;
}
)", saofara::diagnostics::ownership_codes::use_after_move,
        "double move");

    expect_invalid(R"(
fn consume(value: str) -> i32 {
    let owned: str = move value;
    return value == "x";
}

fn main() -> i32 {
    return 0;
}
)", saofara::diagnostics::ownership_codes::use_after_move,
        "parameter read after move");
}

void test_missing_move() {
    expect_invalid(R"(
fn main() -> i32 {
    let first: str = "x";
    let second: str = first;
    return 0;
}
)", saofara::diagnostics::ownership_codes::requires_move,
        "initializer without move");

    expect_invalid(R"(
fn consume(value: str) -> i32 {
    return 0;
}

fn main() -> i32 {
    let value: str = "x";
    return consume(value);
}
)", saofara::diagnostics::ownership_codes::requires_move,
        "argument without move");

    expect_invalid(R"(
fn main() -> i32 {
    let mut target: str = "a";
    let source: str = "b";
    target = source;
    return 0;
}
)", saofara::diagnostics::ownership_codes::requires_move,
        "assignment without move");

    expect_invalid(R"(
fn identity(value: str) -> str {
    return value;
}

fn main() -> i32 {
    return 0;
}
)", saofara::diagnostics::ownership_codes::requires_move,
        "return without move");

    expect_invalid(R"(
let shared: str = "global";

fn main() -> i32 {
    let local: str = shared;
    return 0;
}
)", saofara::diagnostics::ownership_codes::requires_move,
        "global transfer without move");
}

void test_invalid_moves() {
    expect_invalid(R"(
let shared: str = "global";

fn main() -> i32 {
    let local: str = move shared;
    return 0;
}
)", saofara::diagnostics::ownership_codes::move_global,
        "move of a global");

    expect_invalid(R"(
fn main() -> i32 {
    let first: i32 = 1;
    let second: i32 = move first;
    return second;
}
)", saofara::diagnostics::ownership_codes::move_copyable,
        "move of a copyable value");

    expect_invalid(R"(
fn main() -> i32 {
    let mut value: str = "x";
    value = move value;
    return 0;
}
)", saofara::diagnostics::ownership_codes::self_move,
        "self move");

    expect_invalid(R"(
fn bad(value: str) -> str
    requires move value == "x";
{
    return move value;
}

fn main() -> i32 {
    return 0;
}
)", saofara::diagnostics::ownership_codes::move_in_contract,
        "move in a contract");
}

void test_control_flow_use_after_move() {
    expect_invalid(R"(
fn main() -> i32 {
    let flag: bool = true;
    let value: str = "x";

    if flag {
        let owned: str = move value;
        if owned != "x" {
            return 1;
        }
    }

    if value == "x" {
        return 2;
    }

    return 0;
}
)", saofara::diagnostics::ownership_codes::use_after_move,
        "use after a branch may move");

    expect_invalid(R"(
fn main() -> i32 {
    let mut value: str = "x";
    let mut index: i32 = 0;

    while index < 1 {
        let owned: str = move value;
        index = index + 1;
    }

    if value == "x" {
        return 0;
    }

    return 1;
}
)", saofara::diagnostics::ownership_codes::use_after_move,
        "use after a loop may move");

    expect_invalid(R"(
fn main() -> i32 {
    let mut value: str = "x";
    let mut index: i32 = 0;

    while index < 1 && value == "x" {
        let owned: str = move value;
        index = index + 1;
    }

    return 0;
}
)", saofara::diagnostics::ownership_codes::use_after_move,
        "loop back-edge reads a moved value");

    expect_invalid(R"(
fn main() -> i32 {
    let value: str = "x";

    while (move value) == "x" {
    }

    return 0;
}
)", saofara::diagnostics::ownership_codes::use_after_move,
        "loop back-edge moves a reused value");
}

void test_immutable_borrows() {
    expect_exit(R"(
fn same(left: &str, right: &str) -> bool {
    return left == right;
}

fn is_sao(value: &str) -> bool {
    if value == "sao" {
        return true;
    }
    return false;
}

fn main() -> i32 {
    let mut owner: str = "sao";

    {
        let view: &str = &owner;
        if !same(view, "sao") || !is_sao(&owner) {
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
)", 0, "scoped immutable borrows and calls");

    expect_exit(R"(
fn main() -> i32 {
    let view: &str = "literal";
    if view == "literal" && "literal" == view {
        return 0;
    }
    return 1;
}
)", 0, "string literals coerce to immutable references");

    expect_invalid(R"(
fn main() -> i32 {
    let owner: str = "sao";
    let view: &str = &owner;
    let moved: str = move owner;
    return 0;
}
)", saofara::diagnostics::ownership_codes::move_borrowed,
        "cannot move a borrowed string");

    expect_invalid(R"(
fn main() -> i32 {
    let mut owner: str = "sao";
    let view: &str = &owner;
    owner = "fara";
    return 0;
}
)", saofara::diagnostics::ownership_codes::assign_borrowed,
        "cannot assign to a borrowed string");

    expect_invalid(R"(
fn take(value: &str) -> i32 {
    return 0;
}

fn main() -> i32 {
    let owner: str = "sao";
    return take(owner);
}
)", saofara::diagnostics::ownership_codes::requires_borrow,
        "owned string needs an explicit borrow");

    expect_invalid(R"(
fn main() -> i32 {
    let value: i32 = 1;
    let view: &str = &value;
    return 0;
}
)", saofara::diagnostics::ownership_codes::invalid_borrow,
        "only strings can be borrowed");

    expect_invalid(R"(
fn borrow(value: &str) -> &str {
    return value;
}

fn main() -> i32 {
    return 0;
}
)", saofara::diagnostics::ownership_codes::reference_escape,
        "references cannot escape through a return type");

    expect_invalid(R"(
let global: str = "global";
let view: &str = &global;

fn main() -> i32 {
    return 0;
}
)", saofara::diagnostics::ownership_codes::reference_escape,
        "references cannot be stored in globals");

    expect_invalid(R"(
fn main() -> i32 {
    let first: str = "first";
    let second: str = "second";
    let mut view: &str = &first;
    view = &second;
    return 0;
}
)", saofara::diagnostics::ownership_codes::reference_assignment,
        "reference bindings cannot be reassigned");

    expect_invalid(R"(
let mut global: str = "global";

fn main() -> i32 {
    let view: &str = &global;
    return 0;
}
)", saofara::diagnostics::ownership_codes::invalid_borrow,
        "mutable globals cannot be borrowed");

    expect_invalid(R"(
fn pair(view: &str, owned: str) -> i32 {
    return 0;
}

fn main() -> i32 {
    let owner: str = "sao";
    return pair(&owner, move owner);
}
)", saofara::diagnostics::ownership_codes::move_borrowed,
        "temporary borrow blocks a move in the same call");

    expect_exit(R"(
fn main() -> i32 {
    let owner: str = "sao";
    {
        let view: &str = &owner;
        if view != "sao" {
            return 1;
        }
    }
    let moved: str = move owner;
    if moved == "sao" {
        return 0;
    }
    return 1;
}
)", 0, "borrow ends with its lexical scope");
}

void test_mutable_borrows() {
    expect_exit(R"(
fn replace(target: &mut str) -> i32 {
    target = "fara";
    return 0;
}

fn main() -> i32 {
    let mut owner: str = "sao";

    {
        let view: &mut str = &mut owner;
        view = "fara";
    }

    if owner != "fara" {
        return 1;
    }

    replace(&mut owner);

    if owner == "fara" {
        return 0;
    }

    return 1;
}
)", 0, "mutable references write through locals and calls");

    expect_exit(R"(
fn main() -> i32 {
    let mut owner: str = "sao";
    let mut index: i32 = 0;

    while index < 2 {
        let view: &mut str = &mut owner;
        view = "loop";
        index = index + 1;
    }

    if owner != "loop" {
        return 1;
    }

    if index == 0 {
        let view: &mut str = &mut owner;
        view = "then";
    } else {
        let view: &mut str = &mut owner;
        view = "else";
    }

    if owner == "else" {
        return 0;
    }

    return 1;
}
)", 0, "mutable borrows work across loops and branches");

    expect_exit(R"(
fn main() -> i32 {
    let mut owner: str = "sao";

    {
        let view: &mut str = &mut owner;
        view = "fara";
    }

    owner = "post";

    if owner == "post" {
        return 0;
    }

    return 1;
}
)", 0, "mutable borrow ends with its lexical scope");

    expect_exit(R"(
fn main() -> i32 {
    let mut owner: str = "sao";

    {
        let view: &mut str = &mut owner;
        let owner: str = "shadow";

        if owner != "shadow" {
            return 1;
        }
    }

    owner = "post";

    if owner == "post" {
        return 0;
    }

    return 1;
}
)", 0, "a shadowed name does not keep the owner borrowed");

    expect_exit(R"(
fn main() -> i32 {
    let mut owner: str = "sao";

    {
        let view: &str = &owner;
        let owner: str = "shadow";

        if owner != "shadow" {
            return 1;
        }
    }

    owner = "post";

    if owner == "post" {
        return 0;
    }

    return 1;
}
)", 0, "a shared borrow ends despite name shadowing");

    expect_invalid(R"(
fn main() -> i32 {
    let mut owner: str = "sao";
    let first: &mut str = &mut owner;
    let second: &mut str = &mut owner;
    return 0;
}
)", saofara::diagnostics::ownership_codes::borrow_conflict,
        "two mutable borrows cannot alias");

    expect_invalid(R"(
fn main() -> i32 {
    let mut owner: str = "sao";
    let view: &str = &owner;
    let other: &mut str = &mut owner;
    return 0;
}
)", saofara::diagnostics::ownership_codes::borrow_conflict,
        "a mutable borrow conflicts with an immutable borrow");

    expect_invalid(R"(
fn main() -> i32 {
    let mut owner: str = "sao";
    let view: &mut str = &mut owner;
    let other: &str = &owner;
    return 0;
}
)", saofara::diagnostics::ownership_codes::borrow_conflict,
        "an immutable borrow conflicts with a mutable borrow");

    expect_invalid(R"(
fn main() -> i32 {
    let mut owner: str = "sao";
    let view: &mut str = &mut owner;
    let moved: str = move owner;
    return 0;
}
)", saofara::diagnostics::ownership_codes::move_borrowed,
        "a mutable borrow blocks moving the owner");

    expect_invalid(R"(
fn main() -> i32 {
    let mut owner: str = "sao";
    let view: &mut str = &mut owner;
    owner = "fara";
    return 0;
}
)", saofara::diagnostics::ownership_codes::assign_borrowed,
        "a mutable borrow blocks assigning the owner");

    expect_exit(R"(
fn write(target: &mut str) -> i32 {
    target = "one";
    target = "two";
    return 0;
}

fn forward(target: &mut str) -> i32 {
    return write(move target);
}

fn main() -> i32 {
    let mut owner: str = "sao";
    forward(&mut owner);

    if owner == "two" {
        return 0;
    }

    return 1;
}
)", 0, "a mutable reference can be written and forwarded repeatedly");

    expect_invalid(R"(
fn take(target: &mut str) -> i32 {
    return 0;
}

fn main() -> i32 {
    let mut owner: str = "sao";
    let view: &mut str = &mut owner;
    return take(view);
}
)", saofara::diagnostics::ownership_codes::requires_move,
        "mutable references are move-only");

    expect_invalid(R"(
fn main() -> i32 {
    let owner: str = "sao";
    let view: &mut str = &mut owner;
    return 0;
}
)", saofara::diagnostics::ownership_codes::mutable_borrow_immutable,
        "only mutable owners can be borrowed mutably");

    expect_invalid(R"(
let mut global: str = "global";

fn main() -> i32 {
    let view: &mut str = &mut global;
    return 0;
}
)", saofara::diagnostics::ownership_codes::mutable_borrow_global,
        "mutable globals cannot be borrowed mutably");

    expect_invalid(R"(
fn borrow_mut(value: &mut str) -> &mut str {
    return value;
}

fn main() -> i32 {
    return 0;
}
)", saofara::diagnostics::ownership_codes::reference_escape,
        "mutable references cannot escape through a return type");

    expect_invalid(R"(
let global: str = "global";
let view: &mut str = &mut global;

fn main() -> i32 {
    return 0;
}
)", saofara::diagnostics::ownership_codes::reference_escape,
        "mutable references cannot be stored in globals");

    expect_invalid(R"(
fn main() -> i32 {
    let owner: str = "sao";
    let view: &mut str = &owner;
    return 0;
}
)", saofara::diagnostics::type_codes::mismatch,
        "a mutable reference requires an explicit mutable borrow");

    expect_invalid(R"(
fn main() -> i32 {
    let mut owner: str = "sao";
    let first: &mut str = &mut owner;
    let second: &mut str = move first;
    second = "fara";
    first = "again";
    return 0;
}
)", saofara::diagnostics::ownership_codes::use_after_move,
        "a moved mutable reference cannot be written");
}

} // namespace

int main() {
    test_valid_moves();
    test_branch_and_loop_flow();
    test_use_after_move();
    test_missing_move();
    test_invalid_moves();
    test_control_flow_use_after_move();
    test_immutable_borrows();
    test_mutable_borrows();

    std::cout << "[PASS] SAOFARA ownership tests\n";
    return EXIT_SUCCESS;
}
