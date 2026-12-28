SAOFARA Verification Specification

Document: Verification Specification
Language: SAOFARA
Version: 0.1.1
Status: Initial implementation
Target: AI-native systems programming language

---

1. Purpose

This document defines the contract and verification slice of SAOFARA 0.1.0.

It covers function preconditions, postconditions, proof-status reporting and
runtime enforcement. It does not define ownership, borrowing or lifetime
analysis; those remain part of the wider M4 milestone.

2. Contract Syntax

A function declaration may contain contract clauses between its signature and
its body:

fn checked(value: i32) -> i32
    requires value > 0;
    ensures result == value;
{
    return value;
}

`requires` declares a precondition. `ensures` declares a postcondition.
Every clause ends with a semicolon.

Contract expressions are pure boolean expressions over:

- parameters;
- global variables declared before the function;
- literals, unary operators and binary operators;
- `result`, in a postcondition only.

Function calls, assignments, ownership moves and side effects are rejected in
contracts. Contracts observe values without changing ownership.

`result` is contextual: it is an ordinary identifier outside postconditions.
Inside a postcondition it names the value returned by the function. The
postcondition binding shadows a parameter or local with the same name; use a
different name when the distinction matters.

3. Static Verification

The verifier classifies every clause as one of:

- `proved`: the condition constant-folds to true;
- `runtime-checked`: the condition depends on runtime values;
- `violated`: the condition constant-folds to false.

A violated clause is a verification error with code `SAO-VER-001`. The
`saofara verify FILE` command prints one status line per clause and exits with
status 1 when any clause is violated.

The initial verifier deliberately proves only constant conditions. Dynamic
conditions are not silently treated as proved: they are enforced at runtime.
This keeps the distinction between proved, runtime-checked and unverified
properties explicit.

4. Runtime Enforcement

The reference interpreter evaluates every `requires` clause after binding the
parameters and before executing the function body. It evaluates every `ensures`
clause after the body produces a value, with `result` bound to that value.

A failed clause produces a `SAO-RUN-005` diagnostic and terminates execution
with status 1.

The SAO-IR lowering represents each check with a `contracttrap` terminator.
The native backend lowers that terminator to a conditional branch and a call to
`sao_trap_contract_violation`. Native contract failures therefore terminate
with status 1 and print a contract-violation message.

5. Proof-Status Guarantee

A successfully verified program has no clause classified as `violated`.
Every clause is either proved statically or enforced by a runtime check.
No clause is treated as proved merely because the verifier cannot analyze it.

6. Limitations

- Only constant contract conditions are proved statically.
- Contract expressions cannot call functions or move values.
- Contracts do not yet describe aliasing, borrowing or lifetimes.
- Memory safety analysis is not part of this slice.
- The native backend reports a generic contract-violation message; the
  interpreter reports whether the precondition or postcondition failed.

7. Diagnostics

- `SAO-TYPE-011`: invalid contract expression, non-boolean condition or call
- `SAO-OWN-005`: move inside a contract expression
  inside a contract.
- `SAO-VER-001`: contract is false for every execution.
- `SAO-RUN-005`: contract violation at runtime.

8. Testing

Coverage includes:

- parsing and type-checking of valid and invalid contracts;
- proof-status classification in `tests/verify`;
- interpreter enforcement in `tests/runtime`;
- native lowering and enforcement in `tests/backend`;
- CLI `verify` output in `tests/cli`.

The interpreter remains the semantic oracle for native differential tests.
