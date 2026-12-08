#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace airstick {
using Channels = std::array<uint16_t, 16>;
enum class ParseError { Length, Crc, Timeout, Overflow };
struct ParserStats {
    uint32_t frames = 0, crc_errors = 0, length_errors = 0;
    uint32_t timeouts = 0, unknown_frames = 0, discarded_bytes = 0, overflows = 0;
};
class CrsfParser {
public:
    using FrameHandler = void (*)(void*, const Channels&, int64_t);
    using ErrorHandler = void (*)(void*, ParseError);
    static constexpr std::size_t kMaxFrame = 64;
    static constexpr int64_t kPartialTimeoutUs = 10000;
    CrsfParser(FrameHandler frame, ErrorHandler error, void* context)
        : frame_(frame), error_(error), context_(context) {}
    void feed(const uint8_t* bytes, std::size_t size, int64_t now_us);
    void expire(int64_t now_us);
    void overflow();
    const ParserStats& stats() const { return stats_; }
    static uint8_t crc8(const uint8_t* data, std::size_t size);
private:
    void parse(int64_t now_us, bool expired = false);
    void discard(std::size_t count);
    void error(ParseError reason);
    std::array<uint8_t, kMaxFrame> buffer_{};
    std::size_t size_ = 0;
    int64_t last_byte_us_ = 0;
    FrameHandler frame_;
    ErrorHandler error_;
    void* context_;
    ParserStats stats_{};
};
} // namespace airstick
