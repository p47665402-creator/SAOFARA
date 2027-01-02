# SAO-IR Specification

Status: implemented core, version 0.1.0
Scope: typed intermediate representation used between the SAOFARA type checker
and future optimization and native-code stages.

## 1. Purpose

SAO-IR is a typed, control-flow-oriented intermediate representation. It makes
program dependencies explicit, separates source-language semantics from machine
details and provides a validated boundary for optimization and code generation.

SAO-IR is independent of LLVM and of any particular target architecture.

## 2. Types

SAO-IR uses the primitive SAOFARA types:

- `bool`
- `i8`, `i16`, `i32`, `i64`
- `u8`, `u16`, `u32`, `u64`
- `f32`, `f64`
- `str`
- `&str`, an immutable string reference represented as a pointer;
- `&mut str`, an exclusive mutable string reference represented as a pointer to
  an addressable `str` cell;
- `unit`, only as a function return type or call type;
- tuples, written `(T1, T2, ...)`, where every element type is a valid non-unit
  IR type. Tuple values are aggregates and are defined by the `tuple`
  instruction;
- fixed-size arrays, written `[T; N]`, where `T` is a valid non-unit IR type
  and `N` is a positive length. Array values are aggregates and are defined by
  the `array` instruction;
- nominal structs, printed by name such as `Point`, with an ordered field-name
  and field-type list. Struct values are aggregates defined by the `struct`
  instruction.

`invalid` is not a valid IR type. Implicit conversions are not represented.

## 3. Values and SSA

Each function owns a value table. A value identifier is a non-negative integer
index into that table.

Values are produced by:

- function parameters;
- instruction results;
- constants.

Local variables and parameters use SSA values. Mutable locals are updated by
rewriting the current environment binding to a new SSA value. Control-flow
merges create `phi` instructions.

Global variables are memory locations. They are accessed with `load` and
`store` instructions rather than SSA values.

Every value has exactly one definition. Parameters are defined in the entry
block. Instruction results are defined in the block containing the instruction.

## 4. Module

A module contains:

- an optional source name;
- global declarations;
- enum definitions, each with an ordered variant list and payload types;
- functions.

Global and function names are unique within a module.

A global declaration contains a name, a primitive type and a mutability flag.

## 5. Functions and basic blocks

A function contains:

- a name;
- typed parameters;
- a return type;
- an ordered list of basic blocks;
- an entry block identifier;
- a value table.

Block identifiers are contiguous and match their position in the block list.

Every basic block ends with exactly one terminator. Instructions precede the
terminator.

## 6. Instructions

### 6.1 `constant`

Produces a typed literal.

```text
%v0 = const.i32 42
%v1 = const.str "hello"
```

The literal kind must agree with the instruction type.

### 6.2 `unary`

Consumes one operand.

```text
%v1 = unary.neg %v0
%v2 = unary.not %v1
%v3 = unary.borrow %v0
```

- `neg` is defined for signed integers and floating-point values and preserves
  the operand type;
- `not` is defined for `bool` and produces `bool`;
- `borrow` requires a `str` operand and produces `&str`. An immutable borrow
  preserves the string pointer. Mutable references are not produced by `borrow`;
  they are the addressable local slots created by `alloca.str`.

### 6.3 `binary`

Consumes two operands of the same type, except that `eq` and `ne` accept one
`str` and one `&str` operand.

```text
%v2 = binary.add %v0, %v1
%v3 = binary.lt %v2, %v0
```

Arithmetic:

- `add`, `sub`, `mul`, `div`, `rem`;
- operands must be numeric and have the same type;
- `rem` is integer-only;
- the result type is the operand type.

Comparisons:

- `lt`, `le`, `gt`, `ge`: numeric operands, `bool` result;
- `eq`, `ne`: numeric, `bool`, `str`, `&str` or `&mut str` operands, `bool`
  result. A `str` operand and either reference kind may be compared directly;
  all denote string contents.

Logical operations:

- `and`, `or`: `bool` operands and `bool` result;
- source-level `&&` and `||` are lowered to control flow, not to these binary
  instructions, so short-circuit evaluation is preserved.

### 6.4 `call`

Direct call to a module function.

```text
%v1 = call @add(%v0, %v2)
call @log_message(%v0)
```

Argument count and types must match the callee signature. A call to a unit
function has no result. A call to a non-unit function must produce a value.

Calls are treated as observable operations.

### 6.5 `load`

Loads a global.

```text
%v0 = load @counter
```

The result type must match the global type. A load of an uninitialized global is
a runtime trap in the reference runtime model.

### 6.6 `store`

Stores to a global.

```text
store @counter, %v0
```

A store has no result. The value type must match the global type. Stores are
treated as observable operations.

### 6.7 `alloca`, `load.local`, `store.local`, `store.indirect`

These instructions materialize the addressable storage needed by mutable
references.

```text
%slot = alloca.str
store.local %slot, %value
%value2 = load.local %slot
store.indirect %reference, %value3
```

- `alloca.str` produces a `&mut str` slot and has no operands;
- `load.local` consumes one `&mut str` slot and produces the current `str`;
- `store.local` consumes a `&mut str` slot and a `str` and updates local
  storage;
- `store.indirect` consumes a `&mut str` reference and a `str` and writes
  through the reference to its owner.

Local stores have no result and are observable operations.

### 6.8 `tuple`, `extract`, `array`, `array.get`, `struct`, `field`

`tuple` builds a tuple aggregate from one operand per element. `extract`
selects one zero-based tuple element. `array` builds a fixed-size array from
exactly one operand per declared element, and `array.get` reads one element.
`struct` builds a struct aggregate with operands in declaration order, and
`field` selects one zero-based struct field.

```text
%v2 = tuple.(i32, i32)(%v0, %v1)
%v3 = extract %v2[0]
%v4 = array.[i32; 2](%v0, %v1)
%v5 = array.get %v4[%v0]
%v6 = struct.Point(%v0, %v1)
%v7 = field %v6[0]
```

- the result type of `tuple` is a tuple type and its element types match the
  operand types in order;
- `extract` has one tuple operand and an unsigned integer field index;
- the index must be in range and the result type must equal the selected
  element type;
- the result type of `array` is an array type, its operand count equals the
  declared length, and every operand type equals the element type;
- `array.get` has an array operand and an integer index operand; its result
  type equals the array element type;
- the result type of `struct` is a nominal struct type with exactly one field
  name and element type per operand; operands are in declaration order;
- `field` has one struct operand and an unsigned integer field index; the index
  must be in range and the result type must equal the selected field type;
- dynamic array indices are bounds-checked at runtime, with a trap on failure;
- nested structs, tuples and arrays are represented by nested aggregate
  values.

### 6.9 Enum instructions

Enums are nominal value types. The module carries each enum definition, including
variant names and ordered payload types. Variant indices are stable within a
definition and follow declaration order. The current language subset permits
only copyable payload values; recursive enum layouts and owning payloads remain
out of scope until the allocation/drop model is implemented.

`enum.construct` creates one variant. Its result type names the enum, its symbol
names the variant, and its operands match the variant payload types in order.
The instruction metadata records the variant's zero-based declaration index.

`enum.tag` reads the active variant index and returns `u32`.
`enum.payload` extracts one payload field from a named variant. Its symbol
identifies the variant and its unsigned literal stores the zero-based payload
field index. The validator checks the source enum, variant, field index and
result type. The operation is checked at runtime: if the active tag does not
match the named variant, execution traps before reading the payload. This
explicit check keeps the instruction memory-safe even before match CFG
dominance validation is implemented.

```text
%shape = enum.construct Shape::Circle(%radius)
%tag = enum.tag %shape
%radius2 = enum.payload %shape, Shape::Circle[0] checked
```

Pattern matching evaluates its scrutinee exactly once. Each variant arm is
lowered to a tag comparison and conditional branch. Payload extraction and
binding initialization occur only in that variant's matching block. Nested
variant patterns generate nested guarded tests. A wildcard or binding pattern
uses the fallback path. The initial IR uses existing conditional-branch
terminators; a dedicated `switch` terminator is not required for M6.

If a `match` expression returns a value, its arm results merge through a `phi`
in the join block. Every arm must have the same result type, as guaranteed by
semantic analysis. Unreachable arms must not produce reachable IR blocks.

### 6.10 `phi`

Merges one value per predecessor edge.

```text
%v3 = phi [ %v1, bb1 ] [ %v2, bb2 ]
```

Rules:

- a phi cannot appear in the entry block;
- every incoming block must be a predecessor of the containing block;
- each predecessor contributes exactly one incoming value;
- all incoming values and the phi result have the same type;
- each incoming value must dominate its incoming edge.

### 6.11 `numeric.cast`

Performs an explicit, checked conversion from one numeric value to another.

```text
%v1 = cast.i8 %v0
%v2 = cast.f64 %v1
```

- Exactly one operand is required.
- The operand's value-table type is the source type; the instruction result
  type is the target type. The instruction must define a result.
- Both source and target must be one of `i8`, `i16`, `i32`, `i64`,
  `u8`, `u16`, `u32`, `u64`, `f32` or `f64`.
- The conversion is checked and follows
  `NUMERIC_CAST_SPECIFICATION.md`. It never wraps or saturates.
- A runtime conversion failure traps before an invalid or out-of-range
  machine conversion can be executed.
- The optimizer must preserve the instruction unless it proves that replacing
  it preserves both the exact result and failure behavior.
- The JSON instruction kind is `numeric_cast`; the result type and operand
  type together identify the target and source types.

The instruction is part of the M7 implementation under review. Its presence
in this specification does not by itself mean that every native target has
passed conformance validation.

## 7. Terminators

### 7.1 `br`

```text
br bb2
```

Transfers control to one successor.

### 7.2 `condbr`

```text
condbr %v0, bb1, bb2
```

The condition must be `bool`.

### 7.3 `ret`

```text
ret %v0
ret
```

A non-unit function must return a value of its declared return type. A unit
function must not return a value.

### 7.4 `contracttrap`

```text
contracttrap %v0, bb1 ; precondition
```

The condition must be `bool`. When it is true, control transfers to the target
block. When it is false, execution traps with a contract violation.

Contract traps are emitted for every `requires` clause at function entry and
for every `ensures` clause before each return. The comment after the semicolon
is the diagnostic message (`precondition` or `postcondition`).

### 7.5 `unreachable`

Marks a block that must not be executed. Lowering emits it only as a defensive
fallback when a non-unit function reaches the end of a body without a return;
the source type checker normally rejects that program first.

## 8. Global initialization

Source globals are initialized in source order by a synthetic function named
`__saofara_init_globals`. The name is made unique if a source function already
uses it.

The initializer function:

- takes no parameters;
- returns `unit`;
- evaluates each global initializer in order;
- emits one `store` per global;
- ends with `ret`.

A function called during global initialization can observe only globals that
have already been initialized. The reference runtime reports a trap when a
later global is read.

## 9. Textual form

The textual form is intended for tests, debugging and agent inspection. Its
grammar is stable enough for regression tests but it is not the machine
serialization contract. The versioned JSON export is the stable structured
form.

```text
module saofara-ir 0.1.0
source "program.sao"

global @counter : i32 mut

fn @add(%v0: i32, %v1: i32) -> i32 {
bb0: ; entry
  %v2 = binary.add %v0, %v1
  ret %v2
}
```

Block labels are `bbN`. Values are `%vN`. The printer is deterministic for a
given module.

### 9.1 JSON export

`saofara --dump-ir FILE --ir-format=json` and
`saofara --dump-ir-opt FILE --ir-format=json` export the validated module as a
versioned protocol response. The `ir` object contains:

- `source`;
- `globals` with `name`, `type`, `mutable` and `span`;
- `functions` with `name`, `return_type`, `entry`, `parameters`, `values` and
  `blocks`;
- blocks with stable `bbN` identifiers, instruction arrays, terminators and
  spans;
- instructions with `kind`, optional `result`, `type`, `op`, `symbol`,
  `operands`, `literal`, `incoming` and `span`.

Value identifiers are integers scoped to the containing function. Block
references use `bbN` labels. The export contains no pointers, addresses or
timestamps and is deterministic for a given validated module. The JSON schema is
`schema/saofara-protocol-1.0.schema.json`.

## 10. Validation

A module is valid only if all of the following hold.

### 10.1 Module rules

- global names are unique;
- function names are unique;
- global and return types are valid.

### 10.2 Function rules

- enum names and variant names are unique within the module;
- enum variant payload types are valid IR value types;
- the function has at least one block;
- the entry block exists;
- block identifiers match their vector positions;
- every block has a terminator;
- every contract trap has a boolean condition, a valid target and a non-empty
  message;
- every branch target exists;
- every block is reachable from the entry block;
- parameter values are valid and uniquely defined;
- every instruction result is valid and uniquely defined;
- instruction result types match the value table.

### 10.3 Use rules

- every operand refers to a defined value;
- a value defined in the same block appears before its use;
- a value defined in another block dominates the use block;
- phi incoming values dominate their incoming edges.

### 10.4 Instruction rules

- constant literal kinds match their types;
- unary and binary operators satisfy their type rules;
- call arguments match the callee signature;
- global loads and stores match the global type;
- `enum.construct` names a declared enum variant and supplies exactly the declared payload types;
- `enum.tag` consumes an enum and produces `u32`;
- `enum.payload` names a valid variant and payload field, with a result type matching that field;
- phi edges match the CFG predecessors.

Validation diagnostics use `SAO-IR-002`.

## 11. Lowering rules

### 11.1 Statements

- `let`: lower the initializer and bind the name to its SSA value;
- assignment to a local: rebind the name to the new SSA value;
- assignment to a global: emit `store`;
- `return`: lower the value and emit `ret`;
- expression statement: lower the expression and discard an unused result;
- nested block: lower with lexical scoping and restore shadowed bindings;
- `if`: create then, else and merge blocks; create phi nodes for values that
  differ between branches;
- `while`: create a header with phi nodes for loop-carried values, a body and
  an exit block.

### 11.2 Expressions

- literals become typed constants; a string literal used as `&str` becomes a
  `const.str` followed by `unary.borrow`;
- identifiers become local SSA values or `load` instructions for globals;
- `&name` becomes `unary.borrow` applied to the owner's SSA value, or to a
  global load for an immutable global;
- `&mut name` requires `name` to have an `alloca.str` slot; the borrow produces
  that slot directly, and writes through the mutable reference become
  `store.indirect`;
- locals that are mutably borrowed are read with `load.local` after a write so
  the updated value flows through the SSA graph;
- unary and binary operations become instructions;
- calls become `call` instructions;
- enum variant expressions become `enum.construct` instructions;
- `match` evaluates its scrutinee once, emits guarded tag comparisons, extracts payloads only in matching blocks, and merges arm values with `phi` nodes;
- `requires` and `ensures` clauses become `contracttrap` terminators;
- `&&` and `||` become conditional control flow with a `phi` result, preserving
  short-circuit evaluation;
- negative literal minima are emitted as a single typed constant rather than as
  a positive constant followed by negation.

## 12. Optimizer boundary

An optimizer may transform a module only after successful validation. Every
pass must preserve:

- checked integer trap behavior;
- floating-point IEEE 754 behavior;
- call and store side effects;
- global initialization order;
- the meaning of `load` of an uninitialized global.

The optimized module must be validated again before it is consumed by a
backend.

### 12.1 Implemented passes

`saofara::ir::optimize_module` runs a deterministic fixed-point pass manager.

Constant folding evaluates:

- integer unary and binary operations with checked arithmetic;
- floating-point unary, binary and comparison operations with `f32` rounding;
- integer, floating-point, boolean and string equality and ordering where the
  operator is defined.

A fold is applied only when it cannot change trap behavior. Integer overflow,
division by zero, remainder by zero and negating the minimum signed value are
left as instructions so the runtime trap remains observable.

Dead-instruction elimination removes only instructions that are both unused and
safe to remove:

- constants and phi nodes;
- boolean negation;
- floating-point arithmetic;
- comparisons and logical operations.

Calls, global loads, global stores, borrows and integer arithmetic are treated
as observable and are retained even when their results are unused.

Copy propagation replaces a phi whose incoming values are uniform or whose block
has a single predecessor. CSE removes a duplicate unary or binary instruction
when an equivalent instruction already exists earlier in the same block. CFG
simplification folds constant conditional branches, preserves contract traps,
removes branches whose two
targets are identical and bypasses empty branch blocks. Dead-block elimination
removes blocks unreachable from the entry, remaps block identifiers and drops
phi edges from removed predecessors.

The commands `saofara --dump-ir-opt FILE` and
`saofara --dump-ir-opt FILE --ir-format=json` validate, optimize, validate
again and print the result. The optimizer is covered by differential tests that
evaluate unoptimized and optimized IR and compare both with the reference
interpreter.

The validated module is the input to the native backend. With
`SAOFARA_ENABLE_LLVM=ON`, the compiler emits textual LLVM IR and can produce an
object file or executable. The backend contract is in
`NATIVE_BACKEND_SPECIFICATION.md`.

## 13. Future work

- standalone binary serialization;
- dedicated `switch` terminator if tag-comparison chains become a measurable code-generation bottleneck;
- structured instruction metadata;
- verifier coverage for dominance edge cases and unreachable regions;
- source maps for native diagnostics.
