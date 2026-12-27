#ifndef SAOFARA_SUPPORT_STRING_LITERAL_HPP
#define SAOFARA_SUPPORT_STRING_LITERAL_HPP

#include <string>
#include <string_view>

namespace saofara::support {

[[nodiscard]] inline std::string decode_string_literal(std::string_view lexeme) {
    if (lexeme.size() >= 2 && lexeme.front() == '"' && lexeme.back() == '"') {
        lexeme.remove_prefix(1);
        lexeme.remove_suffix(1);
    }

    std::string decoded;
    decoded.reserve(lexeme.size());

    for (std::size_t index = 0; index < lexeme.size(); ++index) {
        const char current = lexeme[index];

        if (current != '\\' || index + 1 >= lexeme.size()) {
            decoded.push_back(current);
            continue;
        }

        const char escaped = lexeme[++index];

        switch (escaped) {
            case 'n': decoded.push_back('\n'); break;
            case 'r': decoded.push_back('\r'); break;
            case 't': decoded.push_back('\t'); break;
            case '0': decoded.push_back('\0'); break;
            case '\\': decoded.push_back('\\'); break;
            case '"': decoded.push_back('"'); break;
            default: decoded.push_back(escaped); break;
        }
    }

    return decoded;
}

} // namespace saofara::support

#endif // SAOFARA_SUPPORT_STRING_LITERAL_HPP
