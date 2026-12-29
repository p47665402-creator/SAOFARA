# SAOFARA Generic Functions Specification

Status: implementation target for M7 phase 1
Language baseline: SAOFARA 0.1.1
Scope: generic functions and call-site type argument inference only

---

## 1. Goal

Add statically checked generic functions without changing the runtime value
model. Generic functions are specialized for concrete types before SAO-IR
lowering (monomorphization). The reference interpreter and native backend
therefore continue to execute ordinary, fully typed functions.

This phase deliberately excludes generic structs/enums, traits, trait objects,
higher-kinded types, specialization, and runtime type erasure.

## 2. Syntax

A generic function declares one or more type parameters after its name:

```sao
fn identity<T>(value: T) -> T {
    return value;
}

fn first_or<T>(value: T, fallback: T) -> T {
    if true {
        return value;
    } else {
        return fallback;
    }
}
```

Type parameters are identifiers scoped to the generic declaration. Duplicate
parameter names are rejected. A type parameter may be used in parameter types,
the return type, and nested supported type constructors only where the current
type system already permits those constructors.

Calls infer type arguments from argument types:

```sao
fn main() -> i32 {
    let answer: i32 = identity(42);
    return answer;
}
```

Explicit type arguments use a turbofish-like form to avoid ambiguity with
comparison operators:

```sao
let answer: i64 = identity::<i64>(42);
```

The number of explicit type arguments must equal the declared generic arity.

## 3. Type inference and checking

1. Each generic function has a fixed, ordered list of type parameters.
2. For an inferred call, the compiler matches each declared parameter type
   against the corresponding actual argument type and collects substitutions.
3. All type parameters must be determined from arguments or explicit type
   arguments. Return-context-only inference is deferred.
4. Repeated occurrences of one type parameter must resolve to the same type.
5. No implicit numeric conversion is introduced by generic inference.
6. Once substitutions are complete, the function body is checked under the
   substituted parameter and return types.
7. Existing ownership, borrowing, contract, control-flow and return rules apply
   unchanged to each concrete instantiation.
8. Recursive generic calls are permitted only when they resolve to an already
   known specialization; unbounded specialization growth must be rejected by a
   deterministic instantiation-depth/count limit.
9. A generic function that cannot be instantiated is not executable and must
   not be emitted into SAO-IR or LLVM output.

## 4. Monomorphization

The compiler creates one concrete specialization for each unique tuple of
generic function identity and concrete type arguments.

- Specialization names are deterministic and collision-safe.
- Repeated calls with the same type tuple reuse one specialization.
- Different concrete type tuples produce distinct specializations.
- The original generic declaration is not emitted as executable code.
- SAO-IR contains only concrete types and ordinary calls after specialization.
- The interpreter and LLVM backend do not need runtime generic metadata.
- Specialization order must be deterministic and independent of hash-map order.

## 5. Initial limitations

M7 phase 1 supports generic functions whose types can be fully substituted
using the current type system. It does not support generic type declarations,
trait bounds, associated types, function values, closures, or dynamic dispatch.
Operations in a generic body are accepted only when they are valid for the
resolved concrete types; there is no implicit universal operator constraint.

Generic functions with contracts are supported only after contract expressions
have been substituted and checked for the concrete specialization. If this
cannot be guaranteed by the implementation, contracts on generic functions
must be rejected with a diagnostic rather than silently skipped.

## 6. Diagnostics

New diagnostics must use stable identifiers and structured explanations.
The implementation should reserve a dedicated `SAO-GEN-*` family for:

- duplicate type parameter;
- unknown type parameter;
- generic arity mismatch;
- conflicting inferred type arguments;
- unresolved type parameter;
- explicit type argument mismatch;
- recursive or excessive specialization;
- unsupported generic construct.

The final identifiers must be registered in the central diagnostic table and
covered by positive and negative tests before the feature is considered done.

## 7. Required conformance tests

### Positive

- identity inferred for each supported primitive type;
- identity with explicit type arguments;
- multiple type parameters;
- repeated type parameter in multiple parameters;
- nested tuple/array type substitution where supported;
- generic function called from another generic function;
- recursive generic function with a finite, already-known specialization;
- deterministic reuse of identical specializations;
- interpreter and native results agree for every supported specialization.

### Negative

- duplicate type parameter names;
- unknown type parameter in a signature;
- missing or excess explicit type arguments;
- conflicting inferred types for repeated parameters;
- a type parameter not inferable from arguments;
- invalid operation after substitution;
- unsupported generic aggregate or contract construct;
- recursive specialization growth exceeding configured limits.

## 8. Completion gate

This phase is complete only when parser, AST, semantic analysis,
specialization, SAO-IR, interpreter, LLVM backend, diagnostics, documentation
and conformance tests agree. A parser-only or type-checker-only implementation
does not count as generic function support.
