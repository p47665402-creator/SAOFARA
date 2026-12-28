#ifndef SAOFARA_PROTOCOL_TRANSPORT_HPP
#define SAOFARA_PROTOCOL_TRANSPORT_HPP

#include <iosfwd>

namespace saofara::protocol {

struct TransportOptions {
    bool llvm_backend = false;
};

[[nodiscard]] int run_jsonl(
    std::istream& input,
    std::ostream& output,
    const TransportOptions& options
);

} // namespace saofara::protocol

#endif // SAOFARA_PROTOCOL_TRANSPORT_HPP
