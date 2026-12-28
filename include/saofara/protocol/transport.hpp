#ifndef SAOFARA_PROTOCOL_TRANSPORT_HPP
#define SAOFARA_PROTOCOL_TRANSPORT_HPP

#include <cstddef>
#include <iosfwd>

namespace saofara::protocol {

inline constexpr std::size_t MAX_JSONL_REQUEST_BYTES = 1024U * 1024U;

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
