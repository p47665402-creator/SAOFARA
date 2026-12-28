SAOFARA

Official Memory Model

Version: 0.1.1
Status: Partially Implemented
Specification: SAOFARA Language Specification 0.1.0

---

1. Purpose

This document defines the initial memory model of the SAOFARA programming language.

Its purpose is to establish predictable memory behavior, prevent memory safety violations and provide a foundation for future ownership and lifetime systems.

The memory model must remain compatible with the language syntax and type system defined in version 0.1.0.

---

2. Design Principles

SAOFARA memory management follows these principles:

1. Memory safety by default.
2. Deterministic object lifetime.
3. No unrestricted memory access.
4. No use-after-free.
5. No double-free.
6. No invalid memory references.
7. Explicit resource management rules.
8. Compiler-verifiable memory operations.
9. Predictable function boundaries.
10. Compatibility with native compilation.

Memory safety must not depend on programmer discipline alone.

---

3. Memory Safety Guarantees

A valid SAOFARA program must not perform:

- Access to memory outside an object's valid lifetime.
- Access through an invalid reference.
- Double deallocation.
- Use-after-free.
- Uninitialized memory reads.
- Invalid pointer dereferencing.
- Memory corruption through unchecked operations.

The compiler and runtime must enforce the guarantees applicable to the language features that are implemented.

---

4. Memory Regions

The implementation may use different physical memory regions.

The conceptual memory model distinguishes:

4.1 Stack Memory

Stack memory may be used for:

- Function-local values.
- Function parameters.
- Temporary values.
- Local execution state.

Local values must not remain accessible after their lifetime ends.

4.2 Heap Memory

Heap memory may be used for:

- Dynamically allocated objects.
- String storage.
- Future dynamically sized data structures.
- Future managed resources.

Heap allocation and deallocation strategies are implementation-defined, provided that the language's memory safety guarantees are preserved.

4.3 Static Memory

Static memory may be used for:

- Global constants.
- Program-wide immutable data.
- Static runtime information.

Global variables and mutable static storage are not introduced by this specification.

---

5. Value Types

The primitive numeric and boolean types defined in "TYPE_SYSTEM.md" are value types.
Structs, tuples and fixed-size arrays of copyable values are also value types:
assigning, passing or returning an aggregate copies it. Version 0.1.0 rejects
move-only fields or elements in structs, tuples and arrays, so aggregate
transfer never moves an owned `str`. Array reads with dynamic indices are
bounds-checked at runtime. Struct field assignment is not implemented; a whole
local struct can be reassigned. Struct values cannot appear at global scope.

They include:

- "bool"
- "i8", "i16", "i32", "i64"
- "u8", "u16", "u32", "u64"
- "f32", "f64"

Their values must have well-defined representations and assignment semantics.

An implementation may optimize their physical storage without changing observable language behavior.

---

6. String Memory

The "str" type represents string values.

String values must be safe to read and must not expose invalid memory access.

The initial language design does not expose raw string pointers.

The implementation may use immutable string storage internally.

The exact string representation, encoding, allocation strategy and optimization techniques must be specified before production implementation.

---

7. Variable Lifetime

A local variable becomes available after its declaration is successfully evaluated.

Its lifetime is associated with its lexical scope.

When the scope ends:

- The variable is no longer accessible.
- Its resources must be released or transferred according to the applicable ownership rules.
- No reference may remain valid if the referenced storage has ceased to exist.

The compiler must reject invalid lifetime usage.

---

8. Ownership Model

SAOFARA is designed to introduce an ownership-based memory safety model.

Ownership rules must ensure that resources have a clearly defined responsible owner.

The initial specification establishes these requirements:

1. Every managed resource must have a defined ownership state.
2. Ownership transfer must be explicit in the language semantics.
3. A resource must not be released while still validly owned.
4. A resource must not be released more than once.
5. Ownership rules must be verifiable by the compiler.

The 0.1.0 implementation defines `move` for explicit ownership transfer. `str`
is move-only; the compiler rejects use-after-move, implicit string copies across
bindings, function arguments and returns, and moves from globals or contracts.
Other primitive types remain copyable.

---

9. Borrowing and References

Version 0.1.0 implements immutable `&str` and exclusive mutable `&mut str`
references. The expression `&owner` produces a shared borrow and `&mut owner`
produces an exclusive borrow. Both remain active until the end of the lexical
scope of the reference binding. Temporary borrows used as call arguments last
until the enclosing statement completes.

The compiler guarantees:

- a borrowed owner cannot be moved or assigned while any borrow is active;
- multiple immutable borrows may coexist;
- a mutable borrow excludes every other borrow of the same owner;
- only mutable local strings can be borrowed mutably;
- references cannot be returned, stored in a global or rebound;
- mutable globals cannot be borrowed;
- `str`, `&str` and `&mut str` values can be compared safely.

Immutable borrows pass the string pointer. Mutable borrows require the owner to
have an addressable cell: the interpreter stores a reference cell, SAO-IR uses
`alloca.str` plus `load.local`, `store.local` and `store.indirect`, and native
code passes and dereferences pointers. Writes through `&mut str` update the
owner's storage.

Lifetimes are inferred from lexical scopes. References are non-escaping;
explicit lifetime annotations are not part of version 0.1.0.

---

10. Allocation and Deallocation

Memory allocation strategies must preserve the language's safety guarantees.

Manual memory deallocation is not part of the version 0.1.0 language syntax.

The runtime or compiler-generated mechanisms must manage resources according to the final ownership model.

The implementation must avoid:

- Double deallocation.
- Invalid deallocation.
- Resource leaks where deterministic cleanup is required.
- Access to deallocated memory.

---

11. Function Boundaries

Function calls must respect memory lifetime and ownership rules.

Function parameters must follow the parameter types declared in the function signature.

Returning a value must not expose invalid references to expired local storage.

Ownership now crosses function boundaries explicitly. A `str` argument must be
passed with `move`, and a `str` return value must be moved out of its local
owner. A function returning `str` produces a fresh owned value for the caller.
A `&str` argument borrows the caller's string for the duration of the call and
cannot be returned. A `&mut str` argument is an exclusive borrow for the
duration of the call and writes through to the caller's storage. `&mut str`
parameters are move-only values inside the callee.

---

12. Memory and Control Flow

Memory cleanup must remain correct across all control-flow paths.

This includes:

- Normal block completion.
- Function return.
- Conditional branches.
- Loop iterations.

Future error-handling mechanisms must also preserve resource safety.

The implementation must not skip required cleanup when control flow changes.

---

13. Concurrency Considerations

Concurrency and parallel memory access are not defined in version 0.1.0.

Future concurrency features must define:

- Data race prevention.
- Shared ownership.
- Mutable access synchronization.
- Thread-safe resource management.
- Memory ordering guarantees.

These features must not weaken existing memory safety guarantees.

---

14. Compiler Requirements

The compiler architecture must eventually support:

1. Memory lifetime analysis.
2. Ownership verification.
3. Reference validation.
4. Resource cleanup analysis.
5. Invalid memory operation detection.
6. Memory-related diagnostics.
7. Memory safety regression tests.

Memory verification must occur before unsafe operations can reach code generation.

---

15. Memory Diagnostics

Memory-related diagnostics must use the "MEM" category defined in "DIAGNOSTICS.md".

The diagnostic system should eventually detect:

- Invalid lifetime usage.
- Use-after-free.
- Invalid references.
- Ownership violations.
- Conflicting mutable access.
- Invalid resource release.

Diagnostic identifiers must remain stable once officially published.

---

16. Performance Requirements

Memory safety must be designed with native performance in mind.

The implementation should prioritize:

- Predictable allocation behavior.
- Minimal unnecessary copying.
- Efficient resource cleanup.
- Optimization without semantic changes.
- Low runtime overhead where possible.

Performance optimizations must never invalidate memory safety guarantees.

---

17. Implementation Status

This document defines the initial memory model design for SAOFARA version 0.1.0.

Move ownership checking for the move-only `str` type is implemented. It
enforces explicit `move`, rejects use-after-move and merges ownership state
across control flow. Immutable and mutable string borrow checking is implemented
with lexical scopes and exclusivity rules. Owners cannot be moved or assigned
while borrowed, references cannot escape, and writes through `&mut str` are
supported by the interpreter, SAO-IR and native backend. Explicit lifetime
annotations, garbage collection and full formal memory verification are not
implemented.

---

18. Future Design Work

Future versions must define:

1. Ownership rules beyond move-only primitive values and string references.
2. Drop and deterministic cleanup semantics.
3. Lifetime parameters and explicit annotations.
4. String representation.
5. Allocation and cleanup semantics.
6. Resource management.
7. Memory safety verification.
8. Concurrency memory guarantees.

---

Project: SAOFARA
Document: Official Memory Model
Version: 0.1.1
Status: Partially Implemented
Repository: p47665402-creator/SAOFARA