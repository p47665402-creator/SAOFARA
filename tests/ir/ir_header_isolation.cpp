#include "saofara/ir/ir.hpp"

#include <type_traits>

static_assert(std::is_default_constructible_v<saofara::ir::LiteralValue>);
static_assert(std::is_default_constructible_v<saofara::ir::Instruction>);
static_assert(std::is_same_v<
    decltype(saofara::ir::Instruction{}.op),
    saofara::ir::Operator
>);
static_assert(std::is_default_constructible_v<saofara::ir::Module>);
static_assert(std::is_same_v<
    decltype(saofara::ir::Instruction{}.literal),
    saofara::ir::LiteralValue
>);
