#ifndef SAOFARA_IR_PRINTER_HPP
#define SAOFARA_IR_PRINTER_HPP

#include "saofara/ir/ir.hpp"

#include <string>

namespace saofara::ir {

[[nodiscard]] std::string dump_module(const Module& module);
[[nodiscard]] std::string dump_function(const Function& function);

} // namespace saofara::ir

#endif // SAOFARA_IR_PRINTER_HPP
