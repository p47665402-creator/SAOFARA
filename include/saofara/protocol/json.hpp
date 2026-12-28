#ifndef SAOFARA_PROTOCOL_JSON_HPP
#define SAOFARA_PROTOCOL_JSON_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace saofara::protocol::json {

class Value {
public:
    enum class Kind {
        Null,
        Boolean,
        Number,
        String,
        Array,
        Object
    };

    using Array = std::vector<Value>;
    using Object = std::vector<std::pair<std::string, Value>>;

    Value() = default;

    [[nodiscard]] static Value null();
    [[nodiscard]] static Value boolean(bool value);
    [[nodiscard]] static Value number(std::int64_t value);
    [[nodiscard]] static Value number(std::uint64_t value);
    [[nodiscard]] static Value raw_number(std::string value);
    [[nodiscard]] static Value string(std::string value);
    [[nodiscard]] static Value array();
    [[nodiscard]] static Value object();

    [[nodiscard]] Kind kind() const noexcept { return kind_; }
    [[nodiscard]] bool is_null() const noexcept;
    [[nodiscard]] bool is_boolean() const noexcept;
    [[nodiscard]] bool is_number() const noexcept;
    [[nodiscard]] bool is_string() const noexcept;
    [[nodiscard]] bool is_array() const noexcept;
    [[nodiscard]] bool is_object() const noexcept;

    [[nodiscard]] bool as_boolean(bool fallback = false) const noexcept;
    [[nodiscard]] std::string_view as_string(
        std::string_view fallback = {}
    ) const noexcept;
    [[nodiscard]] std::string_view number_text() const noexcept;
    [[nodiscard]] const Array& as_array() const noexcept;
    [[nodiscard]] const Object& as_object() const noexcept;

    [[nodiscard]] const Value* find(std::string_view key) const noexcept;
    [[nodiscard]] Value* find(std::string_view key) noexcept;

    Value& set(std::string key, Value value);
    Value& push(Value value);

    [[nodiscard]] std::string dump(bool pretty = false) const;

private:
    Kind kind_ = Kind::Null;
    bool boolean_ = false;
    std::string scalar_;
    Array array_;
    Object object_;
};

[[nodiscard]] std::optional<Value> parse(
    std::string_view text,
    std::string& error
);

} // namespace saofara::protocol::json

#endif // SAOFARA_PROTOCOL_JSON_HPP
