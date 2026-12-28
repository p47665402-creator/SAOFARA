#include "saofara/lexer/lexer.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
    constexpr std::size_t limit = 64U * 1024U;
    const std::size_t length = size < limit ? size : limit;
    const std::string_view source(
        reinterpret_cast<const char*>(data),
        length
    );

    saofara::lexer::Lexer lexer(source, "<fuzz>");
    (void)lexer.tokenize();
    return 0;
}
