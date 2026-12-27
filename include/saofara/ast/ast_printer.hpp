#ifndef SAOFARA_AST_AST_PRINTER_HPP
#define SAOFARA_AST_AST_PRINTER_HPP

#include "saofara/ast/ast.hpp"

#include <string>

namespace saofara::ast {

[[nodiscard]] std::string dump_program(const Program& program);

} // namespace saofara::ast

#endif // SAOFARA_AST_AST_PRINTER_HPP
