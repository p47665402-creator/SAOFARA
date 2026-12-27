#include "../support/test_support.hpp"

#include "saofara/verify/verifier.hpp"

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

void test_contract_statuses() {
    auto compilation = test_support::compile_source(R"(
fn checked(x: i32) -> i32
    requires x > 0;
    ensures result == x;
{
    return x;
}

fn always() -> i32
    requires true;
    ensures true;
{
    return 0;
}

fn impossible() -> i32
    requires false;
{
    return 0;
}

fn main() -> i32 {
    return checked(1);
}
)", "verifier.sao");

    require(!compilation.has_errors(), "contract source must compile");
    require(compilation.program.has_value(), "program must be present");

    const saofara::verify::VerificationResult result =
        saofara::verify::verify_program(*compilation.program);

    require(!result.ok, "false contract must fail verification");
    require(result.contracts.size() == 5,
            "all contract clauses must be reported");
    require(result.contracts[0].status ==
                saofara::verify::ContractStatus::RuntimeChecked,
            "unknown precondition must be runtime-checked");
    require(result.contracts[1].status ==
                saofara::verify::ContractStatus::RuntimeChecked,
            "unknown postcondition must be runtime-checked");
    require(result.contracts[2].status ==
                saofara::verify::ContractStatus::Proved,
            "true precondition must be proved");
    require(result.contracts[3].status ==
                saofara::verify::ContractStatus::Proved,
            "true postcondition must be proved");
    require(result.contracts[4].status ==
                saofara::verify::ContractStatus::Violated,
            "false precondition must be violated");
    require(result.diagnostics.size() == 1,
            "violated contract must produce one diagnostic");
    require(result.diagnostics[0].code ==
                saofara::diagnostics::verification_codes::contract_violation,
            "violated contract diagnostic code");
}

void test_invalid_contracts() {
    auto call = test_support::compile_source(R"(
fn helper(x: i32) -> i32 {
    return x;
}

fn bad(x: i32) -> i32
    requires helper(x) > 0;
{
    return x;
}

fn main() -> i32 { return bad(1); }
)", "contract-call.sao");

    require(call.has_errors(), "calls in contracts must be rejected");
    require(call.has_code(saofara::diagnostics::type_codes::invalid_contract),
            "contract call diagnostic code");

    auto result_in_requires = test_support::compile_source(R"(
fn bad(x: i32) -> i32
    requires result > 0;
{
    return x;
}

fn main() -> i32 { return bad(1); }
)", "contract-result.sao");

    require(result_in_requires.has_errors(),
            "'result' must not be visible in a precondition");

    auto non_bool = test_support::compile_source(R"(
fn bad(x: i32) -> i32
    ensures result;
{
    return x;
}

fn main() -> i32 { return bad(1); }
)", "contract-bool.sao");

    require(non_bool.has_errors(),
            "contract conditions must be boolean");

    auto result_in_body = test_support::compile_source(R"(
fn bad() -> i32
    ensures result == 0;
{
    return result;
}

fn main() -> i32 { return bad(); }
)", "contract-body-result.sao");

    require(result_in_body.has_errors(),
            "'result' must not leak from a postcondition into the body");
}

} // namespace

int main() {
    test_contract_statuses();
    test_invalid_contracts();

    std::cout << "[PASS] verification tests\n";
    return EXIT_SUCCESS;
}
