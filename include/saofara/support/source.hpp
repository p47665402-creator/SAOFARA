
#ifndef SAOFARA_SUPPORT_SOURCE_HPP
#define SAOFARA_SUPPORT_SOURCE_HPP

#include <cstddef>

namespace saofara::support {

struct SourcePosition {
    std::size_t offset = 0;
    std::size_t line = 1;
    std::size_t column = 1;
};

struct SourceSpan {
    SourcePosition start;
    SourcePosition end;
};

} // namespace saofara::support

#endif // SAOFARA_SUPPORT_SOURCE_HPP
