SAOFARA Function Specification

Document: Function Specification
Language: SAOFARA
Version: 0.1.0
Status: Initial Design
Category: Language Semantics
Related Documents: "GRAMMAR.md", "TYPE_SYSTEM.md", "SEMANTIC_RULES.md", "MEMORY_MODEL.md", "SAO_IR_SPECIFICATION.md", "SSA_SPECIFICATION.md", "CONTROL_FLOW_SPECIFICATION.md"

---

1. Purpose

This document defines the initial function model for the SAOFARA programming language.

It specifies:

- Function declarations.
- Parameters and arguments.
- Return types.
- Function calls.
- Scope and visibility.
- Function validation.
- Recursion.
- Integration with SAO-IR and SSA.

This document describes the intended design. It does not claim that a compiler implementation already exists.

2. Design Principles

The function system MUST provide:

1. Explicit function signatures.
2. Static type checking.
3. Deterministic function resolution.
4. Predictable parameter and return behavior.
5. Compatibility with SAO-IR.
6. SSA-compatible lowering.
7. Structured diagnostics.
8. Safe and predictable function composition.

3. Function Declaration

A function is declared using the "fn" keyword.

General syntax:

"fn function_name(parameters) -> return_type { body }"

Example:

"fn add(a: i32, b: i32) -> i32 { return a + b; }"

A function declaration MUST specify:

- A valid function name.
- A parameter list.
- A function body.
- A return type, when the function does not return "unit".

When the return type is omitted, the function MUST be treated as returning "unit".

4. Function Names

Function names MUST follow the identifier rules defined in "GRAMMAR.md".

Function names are case-sensitive.

Two functions with the same name MUST NOT be declared in the same global function namespace in version 0.1.0.

Function overloading is not supported in the initial version.

5. Parameters

A parameter is a named input declared in a function signature.

Example:

"fn multiply(a: i32, b: i32) -> i32 { return a * b; }"

Every parameter MUST have an explicit type.

Parameter names MUST be unique within the same function signature.

Parameters MUST be immutable by default.

A parameter that needs modification MUST use an explicitly declared local mutable variable.

Example:

"fn calculate(value: i32) -> i32 { let mut result: i32 = value; result = result + 1; return result; }"

6. Argument Passing

Arguments are supplied when calling a function.

Example:

"let result: i32 = add(10, 20);"

The number of arguments MUST match the number of declared parameters.

Each argument MUST be type-compatible with its corresponding parameter.

Arguments MUST be evaluated from left to right.

The initial version uses value-based parameter semantics for copyable primitive
values.

`str` is move-only. Passing a string argument transfers ownership and requires
explicit `move`:

"fn consume(value: str) -> i32 { ... }"
"consume(move text);"

A string literal or a function result is a fresh owned value and can be passed
without `move`. A parameter declared as `&str` receives an immutable borrow;
a parameter declared as `&mut str` receives an exclusive mutable borrow and may
write through it. Owned strings require an explicit borrow (`&text` or
`&mut text`); string literals may be passed directly to `&str` parameters. The
borrow lasts for the call and cannot be returned.

7. Return Types

A function MAY return a value.

Example:

"fn get_value() -> i32 { return 42; }"

A function without an explicit return type returns "unit".

Example:

"fn greet() { return; }"

The return expression MUST match the declared return type.

A function returning "unit" MUST NOT return a value.

A non-unit function MUST return a valid value on every reachable completed execution path.

A function returning `str` produces a fresh owned value for its caller. A
function returning an owned string parameter must use `move`:

"fn take(value: str) -> str { return move value; }"

A function MUST NOT declare a `&str` or `&mut str` return type. References are
restricted to locals and parameters so they cannot outlive their owner.

7.1 Contracts

A function declaration may include `requires` and `ensures` clauses before its
body. Each clause is a pure boolean expression.

- `requires` clauses are evaluated after parameter binding and before the body.
- `ensures` clauses are evaluated after the body produces a value.
- `result` names the returned value inside an `ensures` clause.
- Contract expressions cannot call functions, perform assignments or move
  values.

A failed contract is a runtime error. The verifier may prove a constant
condition instead. See "VERIFICATION_SPECIFICATION.md".

8. Return Statement

The "return" keyword terminates the current function execution.

Supported conceptual forms:

"return;"

"return expression;"

The expression form MUST be compatible with the function return type.

A `str` return expression must use `move` unless it is a string literal or a
function result. The compiler MUST reject return statements that violate the
function signature or ownership rules.

9. Function Calls

A function call invokes a declared function.

General conceptual syntax:

"function_name(arguments)"

Example:

"let result: i32 = add(5, 7);"

A function call MUST satisfy:

- The function exists.
- The function is accessible.
- The argument count is correct.
- Argument types are compatible.
- The returned value is used consistently with its type.

A call to a "unit" function MAY be used as a standalone statement.

10. Function Scope

Each function introduces its own local scope.

Parameters and local variables belong to that function scope.

Local variables MUST NOT be directly accessible from another function.

The global function namespace is separate from local variable scopes.

Local variable shadowing follows "SEMANTIC_RULES.md".

11. Visibility

In version 0.1.0, functions declared at the module's top level are visible throughout that module.

The initial version does not define:

- Public or private function modifiers.
- Cross-module visibility.
- Package-level access control.
- Dynamic symbol lookup.

These capabilities MAY be introduced in future versions.

12. Function Overloading

Function overloading is not supported in SAOFARA 0.1.0.

A module MUST NOT contain multiple function declarations with the same name, even if their parameter types differ.

Future overloading rules require a separate specification.

13. Recursion

A function MAY call itself.

Example:

"fn factorial(n: i32) -> i32 { if n <= 1 { return 1; } else { return n * factorial(n - 1); } }"

Recursive calls MUST follow normal function argument and return type rules.

The compiler MUST preserve recursive call semantics.

The initial design does not guarantee tail-call optimization.

14. Mutual Recursion

Mutual recursion occurs when two or more functions call one another.

Support for mutual recursion requires function declarations and signatures to be available during semantic analysis before function bodies are fully validated.

The compiler architecture SHOULD support this analysis strategy.

The exact declaration-order and name-resolution behavior MUST be made consistent across the module.

15. Nested Functions

Nested function declarations are not supported in SAOFARA 0.1.0.

Functions MUST be declared at module level.

Future versions MAY introduce nested functions through an explicit grammar and semantic specification update.

16. Function Type Checking

The type checker MUST validate:

1. Function name uniqueness.
2. Parameter type validity.
3. Parameter name uniqueness.
4. Argument count.
5. Argument type compatibility.
6. Return type compatibility.
7. Return completeness.
8. Function call resolution.
9. Recursive call consistency.
10. Function scope restrictions.

No implicit argument conversion is permitted in version 0.1.0.

17. Function Control Flow

Function bodies MUST comply with "CONTROL_FLOW_SPECIFICATION.md".

Every completed basic block MUST have a valid terminator in the intermediate representation.

Every reachable completed path of a non-unit function MUST return a value of the declared type.

The compiler MUST reject invalid control flow that violates function return requirements.

18. SAO-IR Integration

Functions MUST have an explicit representation in SAO-IR.

A function representation SHOULD contain:

- Function identifier.
- Function name.
- Parameter definitions.
- Parameter types.
- Return type.
- Basic blocks.
- Function-level metadata.

The SAO-IR representation MUST preserve the source-level function signature.

19. SSA Integration

Function parameters MUST be represented as SSA values at function entry.

Each SSA value MUST have exactly one definition.

Function call results MUST be represented as SSA values when the call returns a non-unit value.

Function calls MUST preserve argument ordering and type information.

SSA validation MUST ensure that call operands and results satisfy the applicable type and dominance rules.

20. Function Call Semantics

A function call MUST preserve the following:

- Argument evaluation order.
- Parameter association.
- Function identity.
- Return value semantics.
- Observable side effects.
- Control flow behavior.

Compiler optimizations MUST NOT change the observable behavior of function calls.

21. Diagnostics

The following diagnostic identifiers are reserved for future function validation:

Code| Meaning
SAO-FN-001| Duplicate function declaration
SAO-FN-002| Unknown function
SAO-FN-003| Incorrect argument count
SAO-FN-004| Incompatible argument type
SAO-FN-005| Invalid return type
SAO-FN-006| Missing return on reachable path
SAO-FN-007| Invalid parameter declaration
SAO-FN-008| Duplicate parameter name
SAO-FN-009| Unsupported nested function
SAO-FN-010| Invalid function call context

These identifiers are reserved design entries. They do not imply that diagnostic implementations already exist.

22. Compiler Pipeline Integration

The function system is expected to integrate with:

1. Lexical analysis.
2. Parsing.
3. AST construction.
4. Function declaration collection.
5. Name resolution.
6. Semantic analysis.
7. Type checking.
8. Control flow analysis.
9. SAO-IR generation.
10. SSA construction.
11. Optimization.
12. LLVM lowering.

The implementation MAY adjust internal ordering while preserving all required semantic guarantees.

23. Optimization

Future function-level optimizations MAY include:

- Function inlining.
- Dead function elimination.
- Constant propagation across calls.
- Tail-call optimization.
- Interprocedural analysis.

Every optimization MUST preserve program semantics.

Optimizations MUST respect recursion, side effects, return types and memory safety rules.

24. Versioning

This document defines the initial function design for SAOFARA 0.1.0.

Changes to function declarations, parameter passing, return semantics, recursion or visibility MUST be documented.

Future changes SHOULD preserve compatibility where possible.

25. Implementation Status

Status: Initial Design

This document specifies the intended function model.

Function parsing, signature checking, scope resolution, argument checking,
return checking, recursion and calls are implemented in the front end and
reference interpreter. Native call generation, interprocedural optimization
and the future function extensions are not implemented.

Implementation MUST continue to be accompanied by tests and conformance checks.

---

End of Document