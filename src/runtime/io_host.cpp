#include "saofara/runtime/io_host.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <utility>

namespace saofara::runtime {

StdioIoHost::StdioIoHost(
    std::istream& input,
    std::ostream& output,
    std::ostream& error
) : input_(input), output_(output), error_(error) {}

IoReadResult StdioIoHost::read_line(std::size_t max_bytes) {
    max_bytes = std::min(max_bytes, max_io_line_bytes);
    std::string line;
    line.reserve(max_bytes < 4096 ? max_bytes + 1 : 4096);

    const auto discard_remainder = [this] {
        while (input_.good()) {
            const int discarded = input_.get();
            if (discarded == std::char_traits<char>::eof() ||
                discarded == '\n') {
                break;
            }
        }
    };

    while (true) {
        const int next = input_.get();
        if (next == std::char_traits<char>::eof()) {
            if (input_.bad()) {
                return {IoStatus::Error, {}, "standard input read failed"};
            }
            if (!line.empty() && line.back() == '\r') {
                // A carriage return is a terminator only when followed by LF.
                // At EOF it is ordinary payload and counts against the limit.
            }
            if (line.empty()) {
                return {IoStatus::EndOfFile, {}, {}};
            }
            if (line.size() > max_bytes) {
                return {IoStatus::Error, {}, "input line exceeds configured limit"};
            }
            return {IoStatus::Success, std::move(line), {}};
        }

        const char byte = static_cast<char>(next);
        if (byte == '\n') {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.size() > max_bytes) {
                return {IoStatus::Error, {}, "input line exceeds configured limit"};
            }
            return {IoStatus::Success, std::move(line), {}};
        }

        line.push_back(byte);
        // Permit one extra byte while awaiting LF so an exact-limit payload
        // followed by CRLF is accepted. Any other excess is rejected.
        if (line.size() > max_bytes + 1) {
            discard_remainder();
            return {IoStatus::Error, {}, "input line exceeds configured limit"};
        }
    }
}

IoWriteResult StdioIoHost::write(
    IoStream stream,
    std::string_view bytes
) {
    std::ostream& output = stream == IoStream::Stdout ? output_ : error_;
    if (bytes.empty()) {
        return {IoStatus::Success, 0, {}};
    }
    if (bytes.size() > static_cast<std::size_t>(
            std::numeric_limits<std::streamsize>::max())) {
        return {IoStatus::Error, 0, "standard stream write is too large"};
    }
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!output) {
        return {IoStatus::Error, 0, "standard stream write failed"};
    }
    return {IoStatus::Success, bytes.size(), {}};
}

IoWriteResult write_all(
    IoHost& host,
    IoStream stream,
    std::string_view bytes
) {
    std::size_t written = 0;
    while (written < bytes.size()) {
        const IoWriteResult part = host.write(stream, bytes.substr(written));
        if (part.bytes_written > bytes.size() - written) {
            return {IoStatus::Error, written, "host reported an invalid write count"};
        }
        written += part.bytes_written;
        if (part.status != IoStatus::Success) {
            return {IoStatus::Error, written, part.error.empty()
                ? "standard stream write failed" : part.error};
        }
        if (part.bytes_written == 0) {
            return {IoStatus::Error, written, "standard stream made no write progress"};
        }
    }
    return {IoStatus::Success, written, {}};
}

bool is_valid_utf8(std::string_view bytes) noexcept {
    std::size_t i = 0;
    while (i < bytes.size()) {
        const auto lead = static_cast<std::uint8_t>(bytes[i]);
        if (lead <= 0x7F) {
            ++i;
            continue;
        }

        std::size_t count = 0;
        std::uint32_t codepoint = 0;
        if (lead >= 0xC2 && lead <= 0xDF) {
            count = 2;
            codepoint = lead & 0x1F;
        } else if (lead >= 0xE0 && lead <= 0xEF) {
            count = 3;
            codepoint = lead & 0x0F;
        } else if (lead >= 0xF0 && lead <= 0xF4) {
            count = 4;
            codepoint = lead & 0x07;
        } else {
            return false;
        }

        if (i + count > bytes.size()) return false;
        for (std::size_t j = 1; j < count; ++j) {
            const auto continuation =
                static_cast<std::uint8_t>(bytes[i + j]);
            if ((continuation & 0xC0) != 0x80) return false;
            codepoint = (codepoint << 6) | (continuation & 0x3F);
        }

        if ((count == 3 && codepoint < 0x800) ||
            (count == 4 && codepoint < 0x10000) ||
            (codepoint >= 0xD800 && codepoint <= 0xDFFF) ||
            codepoint > 0x10FFFF) {
            return false;
        }
        i += count;
    }
    return true;
}

} // namespace saofara::runtime
