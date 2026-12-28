SAOFARA

Official Semantic Rules

Version: 0.1.0
Status: Initial Design
Specification: SAOFARA Language Specification 0.1.0

---

1. Purpose

This document defines the semantic rules of the SAOFARA programming language.

It specifies how valid SAOFARA programs must behave independently of their source formatting.

These rules define the meaning of declarations, scopes, variables, functions, expressions and control-flow statements.

---

2. Core Principles

SAOFARA semantic analysis follows these principles:

1. Explicit behavior.
2. Deterministic evaluation.
3. Static type safety.
4. Predictable variable lifetime.
5. Strict mutability rules.
6. Consistent scope resolution.
7. Clear function contracts.
8. Reliable compiler diagnostics.

A program must not depend on unspecified semantic behavior.

---

3. Identifier Rules

Identifiers are case-sensitive.

The following identifiers are different:

- "counter"
- "Counter"
- "COUNTER"

An identifier must follow the lexical rules defined in "GRAMMAR.md".

Reserved keywords cannot be used as identifiers.

---

4. Variable Declarations

Every variable declaration must include:

- An identifier.
- An explicit type.
- An initial value.

Example:

let age: i32 = 20;

Type inference is not supported in version 0.1.0.

A declaration without an initial value is invalid.

---

5. Mutability Rules

Variables declared with "let" are immutable.

Example:

let age: i32 = 20;

Reassignment is invalid.

Variables declared with "let mut" are mutable.

Example:

let mut counter: i32 = 0;
counter = counter + 1;

Only mutable variables may be reassigned.

Mutability does not change the declared type of a variable.

---

6. Scope Rules

SAOFARA uses lexical scoping.

A variable is accessible only within its declared scope and its nested scopes.

The following scopes are defined:

1. Function scope.
2. Block scope.
3. Conditional branch scope.
4. Loop body scope.

A variable declared inside a block is not accessible outside that block.

A variable declared in an outer scope remains accessible inside nested scopes unless shadowed.

---

7. Name Resolution

The compiler resolves identifiers using lexical scope.

When an identifier is referenced:

1. Search the current scope.
2. Search the enclosing scope.
3. Continue toward the outermost accessible scope.
4. Report an error if no declaration is found.

Two variables with the same name cannot be declared in the same scope.

Shadowing an identifier from an outer scope is permitted.

A shadowed variable does not modify the original variable.

---

8. Expression Semantics

Every expression must have a well-defined type.

Expressions must satisfy the type compatibility rules defined in "TYPE_SYSTEM.md".

The compiler must reject invalid operand combinations.

Expression evaluation must follow a deterministic order.

Unless explicitly specified otherwise, operands are evaluated from left to right.

Numeric operations must follow "NUMERIC_SEMANTICS.md".

---

9. Boolean Expressions

Conditions used by "if" and "while" must evaluate to "bool".

Integer values, floating-point values and strings cannot be used directly as conditions.

Example:

let active: bool = true;

if active {
    let status: i32 = 1;
}

The following is invalid:

if 10 {
    let status: i32 = 1;
}

Logical operations must produce boolean results.

---

10. Conditional Statements

An "if" statement evaluates its condition.

If the condition is true, its associated block executes.

Otherwise, the "else" block executes when present.

Only the selected branch is executed.

Variables declared inside a branch remain local to that branch.

---

11. Loop Semantics

The "while" statement evaluates its condition before each iteration.

If the condition is true, the loop body executes.

If the condition is false, the loop terminates.

A loop body may execute zero or more times.

Variables declared inside the loop body are local to that body.

The behavior of integer operations inside loops remains governed by "NUMERIC_SEMANTICS.md".

---

12. Function Semantics

Functions are declared using the syntax defined in "GRAMMAR.md".

Every function parameter must have an explicit type.

Function arguments must match the declared parameter types.

A function call must provide the required number of arguments.

Function return types are explicit when specified.

If a return type is omitted, the function has the unit type.

Functions with a non-unit return type must return a valid value on every possible execution path.

A function may declare `requires` preconditions and `ensures` postconditions.
Contract conditions must have type `bool` and must be pure expressions. Calls,
assignments and ownership moves are invalid inside contracts. In an `ensures`
clause, `result` is bound to the returned value and shadows a parameter or local
with the same name; `result` is an ordinary identifier elsewhere.

A `str` parameter is owned by the function. Transferring it to another function
or returning it requires `move`. A function returning `str` produces a fresh
owned value for its caller.

---

13. Ownership and Move Semantics

`str` is move-only. Every string value has exactly one active owner. Other
primitive values are copyable.

Ownership transfer is explicit:

let first: str = "sao";
let second: str = move first;

Rules:

1. A moved local cannot be read or moved again until it is reinitialized.
2. A `str` value must be moved when it is used as an initializer, assignment
   value, function argument or return value.
3. String literals and function results are fresh values and do not require
   `move`.
4. Global strings are shared read-only values and cannot be moved.
5. `move` applies only to non-copyable local variables.
6. `move` is invalid inside `requires` and `ensures`.
7. A variable cannot be moved into itself with `x = move x`.

Ownership state follows control flow. Branches merge conservatively: a value is
available after an `if` only if every reachable path leaves it available.
A loop body may execute zero or more times, so a value moved by a potentially
executing iteration is considered moved after the loop unless it is
unconditionally reinitialized on every path. A loop back-edge cannot read a
value moved by the loop body.

Ownership violations use the `SAO-OWN-*` diagnostics defined in
`DIAGNOSTICS.md`.

13.1 Immutable String Borrows

`&name` creates an immutable `&str` reference to a local or immutable global
string. A borrow bound by `let` remains active until the end of its lexical
scope. A temporary borrow used as a call argument or expression statement ends
when the enclosing statement completes.

Rules:

1. Only `str` values can be borrowed; other operand types produce
   `SAO-OWN-010`.
2. A borrowed owner cannot be moved while a borrow is active
   (`SAO-OWN-007`) or assigned (`SAO-OWN-008`).
3. Multiple immutable borrows of the same owner are allowed.
4. A `str` argument passed to a `&str` parameter must be borrowed explicitly
   (`SAO-OWN-009`).
5. String literals may initialize `&str` bindings and arguments directly.
6. `&str` values are copyable and do not transfer ownership.
7. References cannot be returned (`SAO-OWN-011`), stored in globals
   (`SAO-OWN-011`) or reassigned (`SAO-OWN-012`).
8. Mutable globals cannot be borrowed immutably.
9. `&str` and `str` values can be compared with `==` and `!=`.

13.2 Mutable String Borrows

`&mut name` creates an exclusive `&mut str` reference to a mutable local
string. The owner must be declared with `let mut`, and the reference is bound
for the same lexical rules as an immutable borrow.

Rules:

1. The owner must be a mutable local. An immutable owner produces
   `SAO-OWN-014`; a global produces `SAO-OWN-015`.
2. No other immutable or mutable borrow of the owner may be active
   (`SAO-OWN-013`).
3. A borrowed owner cannot be moved (`SAO-OWN-007`) or assigned
   (`SAO-OWN-008`).
4. `view = expression` writes an owned `str` through the reference and updates
   the owner; it does not rebind `view`.
5. `&mut str` is move-only. Passing a reference to another function requires
   `move`.
6. References cannot be returned (`SAO-OWN-011`) or stored in globals
   (`SAO-OWN-011`).
7. At the end of the borrow scope the owner becomes mutable again.

Borrow violations use the `SAO-OWN-*` diagnostics defined in `DIAGNOSTICS.md`.

---

14. Return Statements

A "return" statement terminates execution of the current function.

A function with a non-unit return type must return a value compatible with its declared return type.

A function with unit return type may use:

return;

Returning a value from a unit function is invalid.

A return statement outside a function is invalid.

---

15. Function Overloading

Function overloading is not supported in version 0.1.0.

Two functions cannot have the same name in the same declaration scope.

Function resolution must identify exactly one valid function declaration.

---

16. Evaluation and Side Effects

SAOFARA must define deterministic expression evaluation.

The language must not allow compiler optimizations to change observable program behavior.

An optimization is valid only when it preserves the program's defined semantics.

Side effects must be considered when determining whether an expression can be reordered or eliminated.

---

17. Invalid Semantic Operations

The compiler must reject:

- Use of an undeclared variable.
- Assignment to an immutable variable.
- Duplicate declarations in the same scope.
- Invalid function calls.
- Invalid return statements.
- Incompatible expression types.
- Non-boolean conditions.
- Invalid operations under the numeric rules.
- Reading or moving a value after it has been moved.
- Transferring a non-copyable value without `move`.
- Moving a global variable or a copyable value.
- Moving a value inside a contract.

Each detected problem must produce an appropriate diagnostic.

Diagnostic structure is defined in "DIAGNOSTICS.md".

---

18. Semantic Analysis Requirements

The semantic analysis phase must verify:

1. Identifier declaration and resolution.
2. Scope accessibility.
3. Variable mutability.
4. Type compatibility.
5. Function declarations.
6. Function argument compatibility.
7. Return type correctness.
8. Condition types.
9. Control-flow validity.
10. Required return paths.
11. Copyability and explicit ownership transfer.
12. Ownership state across branches and loops.
13. Immutable and mutable borrow validity and lexical borrow scopes.

The compiler must perform these checks before code generation.

---

19. Implementation Status

This document defines the initial semantic design of SAOFARA.

Declaration, scope, mutability, signature, call, return-path, entry-point,
move/ownership and `&str`/`&mut str` borrow rules for the 0.1.0 grammar are
implemented in `include/saofara/sema` and `src/sema`. Explicit lifetime
annotations remain reserved for a future specification; lifetimes are inferred
from lexical scopes.

All rules continue to be validated through compiler tests, semantic analysis
tests and regression tests.

---

Project: SAOFARA
Document: Official Semantic Rules
Version: 0.1.0
Status: Initial Design
Repository: p47665402-creator/SAOFARA