#include "saofara/protocol/json.hpp"

#include <array>
#include <cstdio>
#include <string>
#include <utility>

namespace saofara::protocol::json {

namespace {

const json::Value::Array& empty_array() {
    static const json::Value::Array value;
    return value;
}

const json::Value::Object& empty_object() {
    static const json::Value::Object value;
    return value;
}

void append_utf8(std::string& output, std::uint32_t code_point) {
    if (code_point <= 0x7F) {
        output.push_back(static_cast<char>(code_point));
        return;
    }

    if (code_point <= 0x7FF) {
        output.push_back(static_cast<char>(0xC0 | (code_point >> 6)));
        output.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
        return;
    }

    if (code_point <= 0xFFFF) {
        output.push_back(static_cast<char>(0xE0 | (code_point >> 12)));
        output.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
        return;
    }

    output.push_back(static_cast<char>(0xF0 | (code_point >> 18)));
    output.push_back(static_cast<char>(0x80 | ((code_point >> 12) & 0x3F)));
    output.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
    output.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
}

void append_escaped_string(std::string& output, std::string_view text) {
    output.push_back('"');

    for (const char character : text) {
        const auto value = static_cast<unsigned char>(character);

        switch (value) {
            case '"': output += "\\\""; break;
            case '\\': output += "\\\\"; break;
            case '\b': output += "\\b"; break;
            case '\f': output += "\\f"; break;
            case '\n': output += "\\n"; break;
            case '\r': output += "\\r"; break;
            case '\t': output += "\\t"; break;
            default:
                if (value < 0x20) {
                    std::array<char, 7> buffer{};
                    std::snprintf(
                        buffer.data(),
                        buffer.size(),
                        "\\u%04X",
                        static_cast<unsigned int>(value)
                    );
                    output += buffer.data();
                } else {
                    output.push_back(character);
                }
                break;
        }
    }

    output.push_back('"');
}

void append_indent(std::string& output, int depth) {
    output.append(static_cast<std::size_t>(depth) * 2, ' ');
}

void dump_value(
    std::string& output,
    const Value& value,
    bool pretty,
    int depth
) {
    switch (value.kind()) {
        case Value::Kind::Null:
            output += "null";
            return;
        case Value::Kind::Boolean:
            output += value.as_boolean() ? "true" : "false";
            return;
        case Value::Kind::Number:
            output += value.number_text();
            return;
        case Value::Kind::String:
            append_escaped_string(output, value.as_string());
            return;
        case Value::Kind::Array: {
            const auto& items = value.as_array();
            output.push_back('[');

            if (items.empty()) {
                output.push_back(']');
                return;
            }

            for (std::size_t index = 0; index < items.size(); ++index) {
                if (index != 0) {
                    output.push_back(',');
                }

                if (pretty) {
                    output.push_back('\n');
                    append_indent(output, depth + 1);
                }

                dump_value(output, items[index], pretty, depth + 1);
            }

            if (pretty) {
                output.push_back('\n');
                append_indent(output, depth);
            }

            output.push_back(']');
            return;
        }
        case Value::Kind::Object: {
            const auto& members = value.as_object();
            output.push_back('{');

            if (members.empty()) {
                output.push_back('}');
                return;
            }

            for (std::size_t index = 0; index < members.size(); ++index) {
                if (index != 0) {
                    output.push_back(',');
                }

                if (pretty) {
                    output.push_back('\n');
                    append_indent(output, depth + 1);
                }

                append_escaped_string(output, members[index].first);
                output += pretty ? ": " : ":";
                dump_value(output, members[index].second, pretty, depth + 1);
            }

            if (pretty) {
                output.push_back('\n');
                append_indent(output, depth);
            }

            output.push_back('}');
            return;
        }
    }
}

class Parser {
public:
    Parser(std::string_view text, std::string& error)
        : text_(text), error_(error) {
    }

    [[nodiscard]] std::optional<Value> parse_document() {
        skip_whitespace();

        if (at_end()) {
            fail("empty document");
            return std::nullopt;
        }

        std::optional<Value> value = parse_value(0);

        if (!value) {
            return std::nullopt;
        }

        skip_whitespace();

        if (!at_end()) {
            fail("trailing content after the top-level value");
            return std::nullopt;
        }

        return value;
    }

private:
    static constexpr int max_depth = 128;

    std::string_view text_;
    std::string& error_;
    std::size_t position_ = 0;

    [[nodiscard]] bool at_end() const noexcept {
        return position_ >= text_.size();
    }

    [[nodiscard]] char peek() const noexcept {
        return at_end() ? '\0' : text_[position_];
    }

    void skip_whitespace() {
        while (!at_end()) {
            const char character = text_[position_];

            if (character != ' ' && character != '\t' &&
                character != '\n' && character != '\r') {
                return;
            }

            ++position_;
        }
    }

    void fail(std::string_view message) {
        error_ = "invalid JSON at byte " + std::to_string(position_) +
                 ": " + std::string(message);
    }

    [[nodiscard]] std::optional<Value> parse_value(int depth) {
        if (depth > max_depth) {
            fail("maximum nesting depth exceeded");
            return std::nullopt;
        }

        skip_whitespace();

        if (at_end()) {
            fail("unexpected end of input");
            return std::nullopt;
        }

        switch (peek()) {
            case 'n':
                return parse_literal("null", Value::null());
            case 't':
                return parse_literal("true", Value::boolean(true));
            case 'f':
                return parse_literal("false", Value::boolean(false));
            case '"': {
                std::optional<std::string> value = parse_string();
                if (!value) {
                    return std::nullopt;
                }

                return Value::string(std::move(*value));
            }
            case '[':
                return parse_array(depth + 1);
            case '{':
                return parse_object(depth + 1);
            default:
                return parse_number();
        }
    }

    [[nodiscard]] std::optional<Value> parse_literal(
        std::string_view literal,
        Value value
    ) {
        if (text_.substr(position_, literal.size()) != literal) {
            fail("invalid literal");
            return std::nullopt;
        }

        position_ += literal.size();
        return value;
    }

    [[nodiscard]] std::optional<std::uint32_t> parse_hex_quad() {
        if (position_ + 4 > text_.size()) {
            fail("incomplete unicode escape");
            return std::nullopt;
        }

        std::uint32_t value = 0;

        for (int index = 0; index < 4; ++index) {
            const char character = text_[position_ + static_cast<std::size_t>(index)];
            value <<= 4;

            if (character >= '0' && character <= '9') {
                value += static_cast<std::uint32_t>(character - '0');
            } else if (character >= 'a' && character <= 'f') {
                value += static_cast<std::uint32_t>(character - 'a' + 10);
            } else if (character >= 'A' && character <= 'F') {
                value += static_cast<std::uint32_t>(character - 'A' + 10);
            } else {
                fail("invalid unicode escape");
                return std::nullopt;
            }
        }

        position_ += 4;
        return value;
    }

    [[nodiscard]] std::optional<std::string> parse_string() {
        if (peek() != '"') {
            fail("expected a string");
            return std::nullopt;
        }

        ++position_;
        std::string output;

        while (!at_end()) {
            const auto value = static_cast<unsigned char>(text_[position_]);
            ++position_;

            if (value == '"') {
                return output;
            }

            if (value == '\\') {
                if (at_end()) {
                    fail("unterminated escape sequence");
                    return std::nullopt;
                }

                const char escape = text_[position_];
                ++position_;

                switch (escape) {
                    case '"': output.push_back('"'); break;
                    case '\\': output.push_back('\\'); break;
                    case '/': output.push_back('/'); break;
                    case 'b': output.push_back('\b'); break;
                    case 'f': output.push_back('\f'); break;
                    case 'n': output.push_back('\n'); break;
                    case 'r': output.push_back('\r'); break;
                    case 't': output.push_back('\t'); break;
                    case 'u': {
                        std::optional<std::uint32_t> code_point = parse_hex_quad();
                        if (!code_point) {
                            return std::nullopt;
                        }

                        if (*code_point >= 0xD800 && *code_point <= 0xDBFF) {
                            if (position_ + 2 > text_.size() ||
                                text_[position_] != '\\' ||
                                text_[position_ + 1] != 'u') {
                                fail("missing low surrogate");
                                return std::nullopt;
                            }

                            position_ += 2;
                            std::optional<std::uint32_t> low = parse_hex_quad();
                            if (!low) {
                                return std::nullopt;
                            }

                            if (*low < 0xDC00 || *low > 0xDFFF) {
                                fail("invalid low surrogate");
                                return std::nullopt;
                            }

                            *code_point = 0x10000 +
                                ((*code_point - 0xD800) << 10) +
                                (*low - 0xDC00);
                        } else if (*code_point >= 0xDC00 &&
                                   *code_point <= 0xDFFF) {
                            fail("unexpected low surrogate");
                            return std::nullopt;
                        }

                        append_utf8(output, *code_point);
                        break;
                    }
                    default:
                        fail("invalid escape sequence");
                        return std::nullopt;
                }

                continue;
            }

            if (value < 0x20) {
                fail("unescaped control character in string");
                return std::nullopt;
            }

            output.push_back(static_cast<char>(value));
        }

        fail("unterminated string");
        return std::nullopt;
    }

    [[nodiscard]] std::optional<Value> parse_number() {
        const std::size_t start = position_;

        if (peek() == '-') {
            ++position_;
        }

        if (peek() == '0') {
            ++position_;

            if (peek() >= '0' && peek() <= '9') {
                fail("leading zeros are not allowed");
                return std::nullopt;
            }
        } else if (peek() >= '1' && peek() <= '9') {
            while (peek() >= '0' && peek() <= '9') {
                ++position_;
            }
        } else {
            fail("expected a value");
            return std::nullopt;
        }

        if (peek() == '.') {
            ++position_;

            if (peek() < '0' || peek() > '9') {
                fail("expected digits after the decimal point");
                return std::nullopt;
            }

            while (peek() >= '0' && peek() <= '9') {
                ++position_;
            }
        }

        if (peek() == 'e' || peek() == 'E') {
            ++position_;

            if (peek() == '+' || peek() == '-') {
                ++position_;
            }

            if (peek() < '0' || peek() > '9') {
                fail("expected digits in the exponent");
                return std::nullopt;
            }

            while (peek() >= '0' && peek() <= '9') {
                ++position_;
            }
        }

        return Value::raw_number(
            std::string(text_.substr(start, position_ - start))
        );
    }

    [[nodiscard]] std::optional<Value> parse_array(int depth) {
        ++position_;
        Value result = Value::array();
        skip_whitespace();

        if (peek() == ']') {
            ++position_;
            return result;
        }

        while (true) {
            std::optional<Value> item = parse_value(depth);
            if (!item) {
                return std::nullopt;
            }

            result.push(std::move(*item));
            skip_whitespace();

            if (peek() == ']') {
                ++position_;
                return result;
            }

            if (peek() != ',') {
                fail("expected ',' or ']' in array");
                return std::nullopt;
            }

            ++position_;
        }
    }

    [[nodiscard]] std::optional<Value> parse_object(int depth) {
        ++position_;
        Value result = Value::object();
        skip_whitespace();

        if (peek() == '}') {
            ++position_;
            return result;
        }

        while (true) {
            skip_whitespace();

            std::optional<std::string> key = parse_string();
            if (!key) {
                return std::nullopt;
            }

            skip_whitespace();

            if (peek() != ':') {
                fail("expected ':' after object key");
                return std::nullopt;
            }

            ++position_;

            std::optional<Value> item = parse_value(depth);
            if (!item) {
                return std::nullopt;
            }

            result.set(std::move(*key), std::move(*item));
            skip_whitespace();

            if (peek() == '}') {
                ++position_;
                return result;
            }

            if (peek() != ',') {
                fail("expected ',' or '}' in object");
                return std::nullopt;
            }

            ++position_;
        }
    }
};

} // namespace

Value Value::null() {
    return Value{};
}

Value Value::boolean(bool value) {
    Value result;
    result.kind_ = Kind::Boolean;
    result.boolean_ = value;
    return result;
}

Value Value::number(std::int64_t value) {
    Value result;
    result.kind_ = Kind::Number;
    result.scalar_ = std::to_string(value);
    return result;
}

Value Value::number(std::uint64_t value) {
    Value result;
    result.kind_ = Kind::Number;
    result.scalar_ = std::to_string(value);
    return result;
}

Value Value::raw_number(std::string value) {
    Value result;
    result.kind_ = Kind::Number;
    result.scalar_ = std::move(value);
    return result;
}

Value Value::string(std::string value) {
    Value result;
    result.kind_ = Kind::String;
    result.scalar_ = std::move(value);
    return result;
}

Value Value::array() {
    Value result;
    result.kind_ = Kind::Array;
    return result;
}

Value Value::object() {
    Value result;
    result.kind_ = Kind::Object;
    return result;
}

bool Value::is_null() const noexcept {
    return kind_ == Kind::Null;
}

bool Value::is_boolean() const noexcept {
    return kind_ == Kind::Boolean;
}

bool Value::is_number() const noexcept {
    return kind_ == Kind::Number;
}

bool Value::is_string() const noexcept {
    return kind_ == Kind::String;
}

bool Value::is_array() const noexcept {
    return kind_ == Kind::Array;
}

bool Value::is_object() const noexcept {
    return kind_ == Kind::Object;
}

bool Value::as_boolean(bool fallback) const noexcept {
    return kind_ == Kind::Boolean ? boolean_ : fallback;
}

std::string_view Value::as_string(std::string_view fallback) const noexcept {
    return kind_ == Kind::String ? std::string_view(scalar_) : fallback;
}

std::string_view Value::number_text() const noexcept {
    return kind_ == Kind::Number ? std::string_view(scalar_) : "0";
}

const Value::Array& Value::as_array() const noexcept {
    return kind_ == Kind::Array ? array_ : empty_array();
}

const Value::Object& Value::as_object() const noexcept {
    return kind_ == Kind::Object ? object_ : empty_object();
}

const Value* Value::find(std::string_view key) const noexcept {
    if (kind_ != Kind::Object) {
        return nullptr;
    }

    for (const auto& member : object_) {
        if (member.first == key) {
            return &member.second;
        }
    }

    return nullptr;
}

Value* Value::find(std::string_view key) noexcept {
    if (kind_ != Kind::Object) {
        return nullptr;
    }

    for (auto& member : object_) {
        if (member.first == key) {
            return &member.second;
        }
    }

    return nullptr;
}

Value& Value::set(std::string key, Value value) {
    if (kind_ != Kind::Object) {
        kind_ = Kind::Object;
        scalar_.clear();
        array_.clear();
        object_.clear();
    }

    if (Value* existing = find(key)) {
        *existing = std::move(value);
        return *this;
    }

    object_.emplace_back(std::move(key), std::move(value));
    return *this;
}

Value& Value::push(Value value) {
    if (kind_ != Kind::Array) {
        kind_ = Kind::Array;
        scalar_.clear();
        boolean_ = false;
        object_.clear();
        array_.clear();
    }

    array_.push_back(std::move(value));
    return *this;
}

std::string Value::dump(bool pretty) const {
    std::string output;
    dump_value(output, *this, pretty, 0);
    return output;
}

std::optional<Value> parse(std::string_view text, std::string& error) {
    error.clear();
    Parser parser(text, error);
    return parser.parse_document();
}

} // namespace saofara::protocol::json
