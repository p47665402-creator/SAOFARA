#include "saofara/runtime/io_host.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace {
using namespace saofara::runtime;

void require(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

class MemoryHost final : public IoHost {
public:
    explicit MemoryHost(std::string input = {}, std::size_t chunk = 0)
        : input_(std::move(input)), chunk_(chunk) {}

    IoReadResult read_line(std::size_t max_bytes) override {
        if (read_error_) return {IoStatus::Error, {}, "injected read failure"};
        if (position_ == input_.size()) return {IoStatus::EndOfFile, {}, {}};
        std::string line;
        while (position_ < input_.size() && input_[position_] != '\n') {
            if (line.size() > max_bytes) {
                while (position_ < input_.size() && input_[position_] != '\n') {
                    ++position_;
                }
                if (position_ < input_.size()) ++position_;
                return {IoStatus::Error, {}, "line limit"};
            }
            line.push_back(input_[position_++]);
        }
        const bool terminated = position_ < input_.size();
        if (terminated) ++position_;
        if (terminated && !line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.size() > max_bytes) {
            return {IoStatus::Error, {}, "line limit"};
        }
        return {IoStatus::Success, std::move(line), {}};
    }

    IoWriteResult write(IoStream stream, std::string_view bytes) override {
        if (write_error_) return {IoStatus::Error, 0, "injected write failure"};
        const std::size_t count = chunk_ == 0 || chunk_ > bytes.size()
            ? bytes.size() : chunk_;
        (stream == IoStream::Stdout ? stdout_ : stderr_).append(bytes.data(), count);
        return {IoStatus::Success, count, {}};
    }

    std::string stdout_;
    std::string stderr_;
    bool read_error_ = false;
    bool write_error_ = false;

private:
    std::string input_;
    std::size_t position_ = 0;
    std::size_t chunk_ = 0;
};

void test_read_semantics() {
    MemoryHost host("\nlast-without-newline\r\n");
    const auto empty = host.read_line(64);
    require(empty.status == IoStatus::Success && empty.line.empty(),
        "empty line is data, not EOF");
    const auto final = host.read_line(64);
    require(final.status == IoStatus::Success && final.line == "last-without-newline",
        "final line and CRLF normalization");
    require(host.read_line(64).status == IoStatus::EndOfFile, "EOF is distinct");

    MemoryHost too_long("abcd\n");
    require(too_long.read_line(3).status == IoStatus::Error,
        "oversized line reports an error");

    MemoryHost exact_crlf("1234\r\n");
    const auto exact_line = exact_crlf.read_line(4);
    require(exact_line.status == IoStatus::Success && exact_line.line == "1234",
        "in-memory host accepts CRLF at the exact payload limit");

    MemoryHost failed_input("data");
    failed_input.read_error_ = true;
    require(failed_input.read_line(64).status == IoStatus::Error,
        "read errors are distinct from EOF");

    MemoryHost invalid_input(std::string("\xFF", 1));
    const auto invalid_line = invalid_input.read_line(64);
    require(invalid_line.status == IoStatus::Success &&
            !is_valid_utf8(invalid_line.line),
        "invalid input bytes are detected before becoming language text");
}

void test_write_all() {
    MemoryHost host({}, 2);
    const auto result = write_all(host, IoStream::Stdout, "abcde");
    require(result.status == IoStatus::Success && result.bytes_written == 5,
        "partial writes are retried until complete");
    require(host.stdout_ == "abcde", "partial writes preserve byte order");

    class ZeroHost final : public IoHost {
        IoReadResult read_line(std::size_t) override { return {}; }
        IoWriteResult write(IoStream, std::string_view) override {
            return {IoStatus::Success, 0, {}};
        }
    } zero_host;
    require(write_all(zero_host, IoStream::Stdout, "x").status == IoStatus::Error,
        "zero-byte write cannot spin forever");

    MemoryHost ordered;
    require(write_all(ordered, IoStream::Stdout, "one").status == IoStatus::Success &&
            write_all(ordered, IoStream::Stdout, "two").status == IoStatus::Success &&
            ordered.stdout_ == "onetwo",
        "repeated writes preserve per-stream call order");

    class InvalidCountHost final : public IoHost {
        IoReadResult read_line(std::size_t) override { return {}; }
        IoWriteResult write(IoStream, std::string_view bytes) override {
            return {IoStatus::Success, bytes.size() + 1, {}};
        }
    } invalid_count_host;
    require(write_all(invalid_count_host, IoStream::Stdout, "x").status ==
                IoStatus::Error,
        "invalid host byte counts are rejected");

    MemoryHost failed;
    failed.write_error_ = true;
    require(write_all(failed, IoStream::Stderr, "x").status == IoStatus::Error,
        "write errors propagate");

    class PartialThenFailHost final : public IoHost {
    public:
        IoReadResult read_line(std::size_t) override { return {}; }
        IoWriteResult write(IoStream, std::string_view bytes) override {
            if (calls_++ == 0) {
                const std::size_t count = std::min<std::size_t>(2, bytes.size());
                output_.append(bytes.data(), count);
                return {IoStatus::Success, count, {}};
            }
            return {IoStatus::Error, 0, "injected failure after partial write"};
        }
        std::string output_;
    private:
        std::size_t calls_ = 0;
    } partial_failure;
    const auto partial_result = write_all(
        partial_failure, IoStream::Stdout, "abcd");
    require(partial_result.status == IoStatus::Error &&
            partial_result.bytes_written == 2 &&
            partial_failure.output_ == "ab",
        "write_all reports the committed prefix when a later write fails");
}

void test_utf8() {
    require(is_valid_utf8("plain ASCII"), "ASCII is valid UTF-8");
    require(is_valid_utf8("\xC3\xA9"), "two-byte UTF-8 is valid");
    require(is_valid_utf8("\xF0\x9F\x8C\x8D"), "four-byte UTF-8 is valid");
    require(!is_valid_utf8("\xC0\xAF"), "overlong encodings are rejected");
    require(!is_valid_utf8("\xED\xA0\x80"), "surrogates are rejected");
    require(!is_valid_utf8("\xF4\x90\x80\x80"), "out-of-range code points are rejected");
    require(!is_valid_utf8("\xE2\x82"), "truncated sequences are rejected");
}

void test_stdio_adapter() {
    std::istringstream input("first\r\nsecond");
    std::ostringstream output;
    std::ostringstream error;
    StdioIoHost host(input, output, error);
    const auto first = host.read_line(32);
    const auto second = host.read_line(32);
    require(first.status == IoStatus::Success && first.line == "first",
        "stdio adapter strips CRLF");
    require(second.status == IoStatus::Success && second.line == "second",
        "stdio adapter returns unterminated final line");
    require(host.read_line(32).status == IoStatus::EndOfFile,
        "stdio adapter reports EOF");

    std::istringstream oversized_input("12345\n");
    std::ostringstream oversized_output;
    std::ostringstream oversized_error;
    StdioIoHost bounded(oversized_input, oversized_output, oversized_error);
    require(bounded.read_line(4).status == IoStatus::Error,
        "stdio adapter enforces the input line limit");

    std::istringstream exact_crlf_input("1234\r\n");
    std::ostringstream exact_crlf_output;
    std::ostringstream exact_crlf_error;
    StdioIoHost exact_crlf(exact_crlf_input, exact_crlf_output, exact_crlf_error);
    const auto exact_crlf_line = exact_crlf.read_line(4);
    require(exact_crlf_line.status == IoStatus::Success &&
            exact_crlf_line.line == "1234",
        "CRLF terminator does not consume the payload byte limit");

    std::istringstream zero_limit_input("\r\n");
    std::ostringstream zero_limit_output;
    std::ostringstream zero_limit_error;
    StdioIoHost zero_limit(zero_limit_input, zero_limit_output, zero_limit_error);
    const auto zero_limit_line = zero_limit.read_line(0);
    require(zero_limit_line.status == IoStatus::Success &&
            zero_limit_line.line.empty(),
        "empty CRLF line is valid with a zero-byte payload limit");

    std::istringstream zero_limit_data("x\n");
    std::ostringstream zero_limit_data_output;
    std::ostringstream zero_limit_data_error;
    StdioIoHost zero_limit_bounded(
        zero_limit_data, zero_limit_data_output, zero_limit_data_error);
    require(zero_limit_bounded.read_line(0).status == IoStatus::Error,
        "non-empty line is rejected with a zero-byte payload limit");

    require(write_all(host, IoStream::Stdout, "out").status == IoStatus::Success,
        "stdio stdout write succeeds");
    require(write_all(host, IoStream::Stderr, "err").status == IoStatus::Success,
        "stdio stderr write succeeds");
    require(output.str() == "out" && error.str() == "err",
        "stdio streams remain separate");

    std::istringstream failed_output_input;
    std::ostringstream failed_output;
    std::ostringstream failed_error;
    failed_output.setstate(std::ios::badbit);
    StdioIoHost failing_output(
        failed_output_input, failed_output, failed_error);
    const auto failed_write = failing_output.write(IoStream::Stdout, "x");
    require(failed_write.status == IoStatus::Error,
        "stdio adapter reports an already-failed output stream");
}
}

int main() {
    test_read_semantics();
    test_write_all();
    test_utf8();
    test_stdio_adapter();
    std::cout << "[PASS] runtime I/O host tests\n";
    return EXIT_SUCCESS;
}
