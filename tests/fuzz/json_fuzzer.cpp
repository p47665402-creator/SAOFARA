#include "saofara/protocol/json.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
    constexpr std::size_t limit = 64U * 1024U;
    const std::size_t length = size < limit ? size : limit;
    const std::string_view source(
        reinterpret_cast<const char*>(data),
        length
    );

    std::string error;
    std::optional<saofara::protocol::json::Value> value =
        saofara::protocol::json::parse(source, error);

    if (value) {
        (void)value->dump();
    }

    return 0;
}
