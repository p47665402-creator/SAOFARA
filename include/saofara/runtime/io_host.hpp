#ifndef SAOFARA_RUNTIME_IO_HOST_HPP
#define SAOFARA_RUNTIME_IO_HOST_HPP

#include <cstddef>
#include <istream>
#include <ostream>
#include <string>
#include <string_view>

namespace saofara::runtime {

enum class IoStatus { Success, EndOfFile, Error };
enum class IoStream { Stdout, Stderr };

inline constexpr std::size_t max_io_line_bytes = 1024U * 1024U;

struct IoReadResult {
    IoStatus status = IoStatus::Error;
    std::string line;
    std::string error;
};

struct IoWriteResult {
    IoStatus status = IoStatus::Error;
    std::size_t bytes_written = 0;
    std::string error;
};

class IoHost {
public:
    virtual ~IoHost() = default;
    [[nodiscard]] virtual IoReadResult read_line(
        std::size_t max_bytes
    ) = 0;
    [[nodiscard]] virtual IoWriteResult write(
        IoStream stream,
        std::string_view bytes
    ) = 0;
};

class StdioIoHost final : public IoHost {
public:
    StdioIoHost(std::istream& input, std::ostream& output, std::ostream& error);
    [[nodiscard]] IoReadResult read_line(std::size_t max_bytes) override;
    [[nodiscard]] IoWriteResult write(
        IoStream stream,
        std::string_view bytes
    ) override;

private:
    std::istream& input_;
    std::ostream& output_;
    std::ostream& error_;
};

[[nodiscard]] IoWriteResult write_all(
    IoHost& host,
    IoStream stream,
    std::string_view bytes
);

[[nodiscard]] bool is_valid_utf8(std::string_view bytes) noexcept;

} // namespace saofara::runtime

#endif // SAOFARA_RUNTIME_IO_HOST_HPP
