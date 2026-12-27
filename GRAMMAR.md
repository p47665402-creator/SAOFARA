SAOFARA

Official Language Grammar

Version: 0.1.0
Status: Initial Grammar Draft
Specification: SAOFARA Language Specification 0.1.0

---

1. Purpose

This document defines the initial syntax of the SAOFARA programming language.

It establishes the grammatical rules that the lexer and parser must recognize.

This grammar describes the initial language core. Advanced features will be introduced through future specification versions.

2. Lexical Rules

2.1 Identifiers

Identifiers must:

- Begin with a letter or underscore.
- Contain letters, digits or underscores.
- Be case-sensitive.
- Not use reserved keywords.

Examples:

name
user_id
calculate_total
_private

2.2 Comments

Single-line comments begin with "//".

// This is a comment

2.3 Reserved Keywords

Initial reserved keywords:

fn
let
mut
if
else
while
return
true
false

2.4 Primitive Types

Initial primitive types:

bool
i8
i16
i32
i64
u8
u16
u32
u64
f32
f64
str

3. Program Structure

A SAOFARA program consists of declarations and function definitions.

Example:

fn main() -> i32 {
    return 0;
}

4. Variables

Immutable variables use "let".

let age: i32 = 20;

Mutable variables use "let mut".

let mut counter: i32 = 0;

Variable declarations require an explicit type in version 0.1.0.

5. Functions

Functions are declared using "fn".

fn add(a: i32, b: i32) -> i32 {
    return a + b;
}

Functions without a return value may omit the return type.

fn greet() {
    return;
}

6. Conditions

SAOFARA uses "if" and "else".

if age >= 18 {
    return true;
} else {
    return false;
}

Conditions must evaluate to "bool".

7. Loops

The initial grammar supports "while".

let mut count: i32 = 0;

while count < 10 {
    count = count + 1;
}

8. Expressions and Operators

Arithmetic

+
-
*
/
%

Comparison

==
!=
<
>
<=
>=

Logical

&&
||
!

Assignment

=

Operator precedence, from highest to lowest:

1. Function calls and parentheses.
2. Unary operators.
3. Multiplication, division and remainder.
4. Addition and subtraction.
5. Comparisons.
6. Equality.
7. Logical AND.
8. Logical OR.
9. Assignment.

9. Formal Grammar (EBNF)

program        = { declaration } ;

declaration    = function_decl
               | variable_decl ;

function_decl  = "fn", identifier, "(",
                 [ parameters ], ")",
                 [ "->", type ], block ;

parameters     = parameter, { ",", parameter } ;

parameter      = identifier, ":", type ;

variable_decl  = "let", [ "mut" ],
                 identifier, ":", type,
                 "=", expression, ";" ;

type           = primitive_type ;

primitive_type = "bool"
               | "i8" | "i16" | "i32" | "i64"
               | "u8" | "u16" | "u32" | "u64"
               | "f32" | "f64"
               | "str" ;

block          = "{", { statement }, "}" ;

statement      = variable_decl
               | assignment
               | return_stmt
               | if_stmt
               | while_stmt
               | expression_stmt
               | block ;

assignment     = identifier, "=", expression, ";" ;

return_stmt    = "return", [ expression ], ";" ;

if_stmt        = "if", expression, block,
                 [ "else", block ] ;

while_stmt     = "while", expression, block ;

expression_stmt = expression, ";" ;

expression     = logical_or ;

logical_or     = logical_and,
                 { "||", logical_and } ;

logical_and    = equality,
                 { "&&", equality } ;

equality       = comparison,
                 { ("==" | "!="), comparison } ;

comparison     = additive,
                 { ("<" | ">" | "<=" | ">="), additive } ;

additive       = multiplicative,
                 { ("+" | "-"), multiplicative } ;

multiplicative = unary,
                 { ("*" | "/" | "%"), unary } ;

unary          = [ "!" | "-" ], primary ;

primary        = integer
               | float
               | string
               | boolean
               | identifier, [ call_suffix ]
               | "(", expression, ")" ;

call_suffix    = "(", [ arguments ], ")" ;

arguments      = expression, { ",", expression } ;

boolean        = "true" | "false" ;

identifier     = letter, { letter | digit | "_" } ;

integer        = digit, { digit } ;

float          = digit, { digit }, ".", digit, { digit } ;

string         = '"', { string_character }, '"' ;

letter         = "A"…"Z" | "a"…"z" | "_" ;

digit          = "0"…"9" ;

10. Syntax Restrictions

The initial language version requires:

- Explicit variable types.
- Semicolons after variable declarations and expression statements.
- Braces around function and control-flow blocks.
- Boolean conditions for "if" and "while".
- Explicit "return" statements where required.
- Mutable variables declared with "let mut".

Assignments to immutable variables must be rejected by semantic analysis.

11. Example Program

fn add(a: i32, b: i32) -> i32 {
    return a + b;
}

fn main() -> i32 {
    let mut result: i32 = add(10, 20);

    if result > 20 {
        result = result + 1;
    }

    return result;
}

12. Future Grammar Extensions

The following features are not part of the initial grammar:

- Structures and enumerations.
- Generics.
- Modules and imports.
- Ownership and borrowing syntax.
- Error-handling expressions.
- Contract declarations.
- Effect declarations.
- Async programming.
- Pattern matching.

These features require separate specifications before implementation.

---

Project: SAOFARA
Document: Official Language Grammar
Version: 0.1.0
Status: Initial Draft