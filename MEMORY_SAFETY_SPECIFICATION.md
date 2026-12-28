SAOFARA Memory Safety Specification

Document: Memory Safety Specification
Language: SAOFARA
Version: 0.1.0
Status: Partially Implemented
Target: AI-native systems programming language

---

1. Purpose

This document defines the initial memory safety model of SAOFARA.

The memory safety model establishes rules for ownership, borrowing, references, lifetimes, resource management, and memory access.

Its primary objective is to prevent memory errors while preserving predictable native performance.

This document describes an initial design. The implemented 0.1.0 subset is
explicit ownership transfer for the move-only `str` type, use-after-move
rejection, copyability rules and ownership-state merging across branches and
loops. References, borrowing and explicit lifetime analysis are specified here
but remain unimplemented.

2. Design Principles

SAOFARA memory safety MUST follow these principles:

- Memory safety by default.
- Explicit ownership semantics.
- Controlled mutable access.
- No implicit use-after-free.
- No dangling references.
- No data races in safe code.
- Predictable resource cleanup.
- Compile-time verification whenever possible.
- Minimal runtime overhead.
- Clear diagnostics for AI-generated code.

3. Memory Safety Architecture

The proposed memory safety system consists of:

1. Ownership analysis.
2. Borrow checking.
3. Reference validation.
4. Lifetime analysis.
5. Mutability verification.
6. Resource cleanup analysis.
7. Unsafe operation isolation.
8. Memory safety diagnostics.

These mechanisms MUST integrate with semantic analysis and the type checker.

4. Ownership Model

Every owned value MUST have one clearly defined owner.

The owner is responsible for the value's lifetime and resource cleanup.

The initial design adopts a single-owner model.

Rules:

- An owned value MUST have exactly one active owner.
- Ownership transfer MUST invalidate the previous owner's ability to use the transferred value.
- Copy operations MUST follow explicitly defined type semantics.
- Destruction MUST occur when the owner's lifetime ends.
- Ownership MUST NOT be duplicated implicitly for non-copyable values.

The implemented 0.1.0 subset applies these rules to `str`, the first
non-copyable type. All other primitive types are copyable. The compiler enforces
these rules during semantic analysis.

5. Ownership Transfer

Ownership transfer moves responsibility for a value from one owner to another.

After a successful transfer:

- The previous owner MUST NOT access the moved value.
- The new owner becomes responsible for its lifetime.
- The compiler MUST detect invalid use of the previous owner.

Ownership transfer MUST be explicit in the language semantics, even if its syntax is later simplified.

Implemented syntax:

let first: str = "sao";
let second: str = move first;

After `move first`, the binding `first` is unavailable until it is
reinitialized. Moving a global, a copyable value or a value inside a contract is
rejected. String literals and function results are fresh values and do not need
`move`.

6. Copy Semantics

SAOFARA MUST distinguish between copyable and non-copyable types.

A copyable type MAY be duplicated according to its defined copy semantics.

A non-copyable type MUST NOT be duplicated through ordinary assignment or parameter passing.

Copy operations MUST NOT silently duplicate ownership of an exclusive resource.

The default behavior for resource-owning types SHOULD be move semantics.

Implemented rule: `str` is move-only. The semantic analyzer also requires
`move` when a string is passed as an argument, returned from a function or
assigned to another variable.

7. Borrowing Model

Borrowing allows temporary access to a value without transferring ownership.

A borrow MUST NOT extend the lifetime of its owner.

SAOFARA MUST support:

- Immutable borrowing.
- Mutable borrowing.

Borrowing rules MUST be verified by the compiler.

Version 0.1.0 implements immutable `&str` and exclusive mutable `&mut str`
references with lexical borrow scopes.

The implemented analyzer records active immutable and mutable borrows on each
owner. It rejects a move or assignment while a borrow is active, rejects mutable
or immutable borrows that conflict with an existing mutable borrow, rejects
references that escape through a return type or a global initializer, rejects
reference rebinding, rejects borrowing non-string values, rejects mutable
borrows of immutable owners and rejects all borrows of mutable globals. String
literals have static storage and may initialize `&str` values without a local
owner.

8. Immutable References

An immutable reference provides read-only access to a value.

Multiple immutable references MAY coexist when their lifetimes are valid.

While immutable references are active, the referenced value MUST NOT be modified through another safe access path.

Immutable references MUST NOT permit ownership transfer.

Implemented rule: `&name` creates an immutable `&str` borrow. The semantic
analyzer permits multiple simultaneous borrows of the same string but rejects
moving or assigning the owner until the borrow scope ends.

9. Mutable References

A mutable reference provides exclusive mutable access to a value.

At any given time, a value MUST NOT have more than one active mutable reference.

While a mutable reference is active:

- Other mutable references MUST NOT exist.
- Conflicting immutable references MUST NOT exist.
- Access through the original owner MUST follow borrowing restrictions.

These rules MUST be enforced by the borrow checker.

Implemented rule: `&mut name` creates an exclusive mutable borrow. It requires a
mutable local owner. While active, no other immutable or mutable borrow may
exist and the owner cannot be moved or assigned. Writes through the reference
update the owner's storage. `&mut str` values are move-only and cannot be
returned, stored in globals or rebound.

10. Borrowing Exclusivity

SAOFARA MUST enforce the following access principle:

- Multiple compatible immutable borrows are permitted.
- One exclusive mutable borrow is permitted.
- Conflicting mutable and immutable borrows are prohibited.

The compiler MUST reject violations that can be established statically.

Version 0.1.0 implements both parts of this principle for strings: multiple
immutable `&str` borrows are permitted, one exclusive `&mut str` borrow is
permitted, and conflicting borrows are rejected. Ownership transfer or mutation
of the owner is rejected while any borrow is active.

11. Lifetime Model

A lifetime describes the period during which a value or reference remains valid.

Every reference MUST remain within the lifetime of the value it references.

A reference MUST NOT outlive its owner.

The compiler MUST analyze lifetime relationships.

Lifetime annotations MAY be introduced where automatic lifetime inference is insufficient.

The exact annotation syntax is reserved for a future language specification.

Version 0.1.0 enforces lexical variable and borrow lifetimes. A borrow ends at
the closing brace of the block that declares it. A temporary borrow passed as a
call argument ends when the enclosing statement completes. Explicit lifetime
annotations are not yet available.

12. Lifetime Inference

The compiler SHOULD infer lifetimes automatically whenever the result is unambiguous.

Explicit lifetime information SHOULD only be required when necessary.

Inference MUST NOT weaken memory safety guarantees.

Version 0.1.0 implements lexical lifetime inference. Every reference receives
the lifetime of its lexical scope. Parameters are valid for the duration of the
call. Branch and loop merges preserve the enclosing borrow state, and scoped
reference bindings release their borrow on scope exit. References cannot escape,
so no inferred lifetime can exceed its owner's lifetime. The language does not
adopt explicit lifetime annotations in 0.1.0; that syntax remains a future
language decision.

If a lifetime cannot be proven valid, the compiler MUST reject the program or require a clearly defined safe alternative.

13. Dangling Reference Prevention

A dangling reference is a reference to memory whose valid lifetime has ended.

Safe SAOFARA code MUST NOT create dangling references.

The compiler MUST reject:

- Returning references to expired local variables.
- Storing references beyond their owner's lifetime.
- Accessing values after their destruction.
- Invalid reference propagation.

14. Use-After-Free Prevention

Safe code MUST NOT access a resource after its release.

The ownership system MUST ensure that released values cannot be accessed through valid safe references.

The compiler MUST detect statically identifiable use-after-free operations.

Runtime checks MAY be used where static verification is insufficient and the language semantics explicitly permit them.

15. Double-Free Prevention

A resource MUST NOT be released more than once through safe ownership operations.

Ownership transfer and destruction rules MUST prevent multiple owners from independently releasing the same exclusive resource.

Invalid destruction operations MUST be rejected or handled according to explicitly defined runtime safety rules.

16. Stack and Heap Safety

Stack and heap memory MUST follow the same ownership and reference validity principles.

Stack allocation MUST respect lexical and execution lifetimes.

Heap allocation MUST have clearly defined ownership and release behavior.

Heap allocation MUST NOT automatically imply unrestricted access.

17. Array and Buffer Safety

Safe array and buffer operations MUST prevent invalid memory access.

The language MUST define rules for:

- Index validation.
- Bounds checking.
- Buffer access.
- Slicing.
- Reference validity after mutation.
- Memory access after deallocation.

Operations whose safety cannot be established statically MUST use the required runtime checks.

18. Data Race Prevention

Safe SAOFARA code MUST prevent data races.

Concurrent access to shared mutable state MUST follow an explicitly defined synchronization model.

The initial memory safety design establishes the following requirement:

A mutable value MUST NOT be accessed concurrently through conflicting unsynchronized references.

The complete concurrency and synchronization model requires a separate specification.

19. Resource Management

Resources MUST have clearly defined ownership and cleanup behavior.

Examples include:

- Heap allocations.
- File handles.
- Network connections.
- Operating system resources.
- Other external resources.

Resource cleanup MUST be predictable.

The language SHOULD support deterministic destruction when ownership ends.

20. Unsafe Operations

SAOFARA MAY provide an explicitly marked unsafe mechanism for operations that cannot be verified by the normal safety system.

Unsafe operations MAY include:

- Raw pointer manipulation.
- Direct memory access.
- Foreign function interfaces.
- Platform-specific low-level operations.

Unsafe operations MUST be clearly identifiable.

Unsafe code MUST NOT silently disable safety checks across unrelated code.

The exact unsafe syntax and rules require a separate specification.

21. Raw Pointer Restrictions

Raw pointers MUST NOT be treated as automatically safe references.

Their dereferencing and lifetime requirements MUST be explicitly documented.

Safe code MUST NOT gain unrestricted memory access merely by converting a reference into a raw pointer.

The compiler MUST clearly distinguish raw pointer operations from ordinary reference operations.

22. Type System Integration

The memory safety system MUST integrate with "TYPE_SYSTEM.md".

Types MUST provide sufficient information to determine:

- Whether a value is copyable.
- Whether ownership can be transferred.
- Whether borrowing is permitted.
- Whether mutation is permitted.
- Whether destruction is required.

The type checker MUST reject operations that violate memory safety constraints.

23. Semantic Analysis Integration

Memory safety verification MUST integrate with semantic analysis.

The compiler pipeline SHOULD perform:

1. Name resolution.
2. Type checking.
3. Ownership analysis.
4. Borrow checking.
5. Lifetime analysis.
6. Memory safety validation.

The exact pipeline ordering MAY evolve as the compiler architecture develops.

24. SAO-IR Integration

SAO-IR MUST preserve memory safety information required by later compiler stages.

Ownership transfers, reference relationships, and relevant lifetime constraints MUST NOT be discarded before their required verification is complete.

Compiler transformations MUST preserve established memory safety guarantees.

25. Diagnostics

Memory safety diagnostics MUST follow "DIAGNOSTICS.md".

Diagnostics SHOULD identify:

- Invalid ownership transfer.
- Use after move.
- Conflicting borrows.
- Invalid mutable access.
- Lifetime violations.
- Dangling reference risks.
- Invalid resource destruction.
- Unsafe operation violations.

Diagnostics SHOULD provide the source location and a practical correction suggestion whenever possible.

26. AI Agent Compatibility

The memory safety system MUST be understandable to AI coding agents.

The compiler SHOULD provide structured diagnostics that identify:

- The violated rule.
- The affected value.
- The conflicting access.
- The relevant source locations.
- A safe correction strategy.

The compiler MUST reject unsafe code even when it was generated by an AI agent.

AI-generated code MUST receive the same verification as human-written code.

27. Performance Requirements

Memory safety verification SHOULD occur primarily at compile time.

Runtime checks SHOULD only be introduced when required by the language semantics.

The compiler SHOULD avoid unnecessary runtime overhead.

Performance optimizations MUST NOT invalidate ownership, borrowing, or lifetime guarantees.

28. Testing Requirements

Tests MUST cover:

- Ownership transfer.
- Invalid use after move.
- Copy semantics.
- Immutable borrowing.
- Mutable borrowing.
- Conflicting references.
- Lifetime violations.
- Dangling references.
- Use-after-free.
- Double-free.
- Array bounds.
- Resource cleanup.
- Unsafe operation boundaries.
- Data race prevention.

Both valid and invalid programs MUST be tested. The implemented 0.1.0 subset is
covered by `tests/ownership/ownership_tests.cpp`, CLI fixtures and native/IR
differential tests. The same corpus covers valid scoped borrows, move and
assignment while borrowed, missing borrows, escaping references, reference
globals and reference reassignment. Mutable-reference, explicit-lifetime and
data-race tests remain future work.

29. Security Requirements

Memory safety MUST be a core security property of SAOFARA.

Safe code MUST prevent memory corruption caused by invalid ownership or reference operations.

The compiler MUST NOT silently accept violations of established safety rules.

Unsafe operations MUST remain explicitly identifiable and auditable.

30. Compatibility Rules

This specification MUST remain consistent with:

- "SPECIFICATION.md"
- "TYPE_SYSTEM.md"
- "SEMANTIC_RULES.md"
- "MEMORY_MODEL.md"
- "COMPILER_ARCHITECTURE.md"
- "SAO_IR_SPECIFICATION.md"
- "RUNTIME_SPECIFICATION.md"
- "ERROR_HANDLING_SPECIFICATION.md"

Conflicting definitions MUST be resolved through explicit specification updates.

31. Implementation Status

This document defines the initial memory safety design of SAOFARA.

Move ownership analysis is implemented for the move-only `str` type, with
automated tests for valid moves, use-after-move, missing transfers, branch and
loop merging, moves from globals and contract moves. Immutable `&str` and
mutable `&mut str` borrow checking is implemented with lexical scopes,
including rejection of conflicting borrows, moves and assignments while
borrowed, reference escape through returns or globals, reference rebinding and
invalid borrow targets. Explicit lifetime annotations remain unimplemented;
lifetimes are inferred lexically.

Further implementation requires compiler source code, automated tests, and
verification.

---

End of Memory Safety Specification