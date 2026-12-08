#include "crsf.hpp"
#include <cstring>

namespace airstick {
uint8_t CrsfParser::crc8(const uint8_t* data, std::size_t size) {
    uint8_t crc = 0;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = static_cast<uint8_t>((crc << 1) ^ ((crc & 0x80) ? 0xD5 : 0));
        }
    }
    return crc;
}
void CrsfParser::discard(std::size_t count) {
    std::memmove(buffer_.data(), buffer_.data() + count, size_ - count);
    size_ -= count;
}
void CrsfParser::error(ParseError reason) {
    if (error_) error_(context_, reason);
}
void CrsfParser::overflow() {
    size_ = 0;
    ++stats_.overflows;
    error(ParseError::Overflow);
}
void CrsfParser::expire(int64_t now_us) {
    if (size_ && now_us - last_byte_us_ >= kPartialTimeoutUs) {
        ++stats_.timeouts;
        error(ParseError::Timeout);
        parse(now_us, true); // Salvage complete frames after an abandoned candidate.
    }
}
void CrsfParser::feed(const uint8_t* bytes, std::size_t size, int64_t now_us) {
    expire(now_us);
    for (std::size_t i = 0; i < size; ++i) {
        if (size_ == buffer_.size()) overflow();
        buffer_[size_++] = bytes[i];
        last_byte_us_ = now_us;
        parse(now_us);
    }
}
void CrsfParser::parse(int64_t now_us, bool expired) {
    while (size_) {
        // Receiver-to-controller packets use the FC address or broadcast.
        if (buffer_[0] != 0xC8 && buffer_[0] != 0x00) {
            ++stats_.discarded_bytes; discard(1); continue;
        }
        if (size_ < 2) {
            if (expired) discard(1);
            return;
        }
        const std::size_t length = buffer_[1];
        if (length < 2 || length > kMaxFrame - 2) {
            ++stats_.length_errors; error(ParseError::Length); discard(1); continue;
        }
        const std::size_t total = length + 2;
        if (size_ < total) {
            if (expired) { discard(1); continue; }
            return;
        }
        if (crc8(buffer_.data() + 2, length - 1) != buffer_[total - 1]) {
            ++stats_.crc_errors; error(ParseError::Crc); discard(1); continue;
        }
        if (buffer_[2] == 0x16) {
            if (length < 24) {
                ++stats_.length_errors; error(ParseError::Length);
            } else {
                Channels channels{};
                for (std::size_t channel = 0; channel < channels.size(); ++channel) {
                    // Explicit bit extraction avoids unaligned access and C bitfield layout.
                    uint16_t value = 0;
                    for (std::size_t bit = 0; bit < 11; ++bit) {
                        const auto position = channel * 11 + bit;
                        value |= static_cast<uint16_t>(((buffer_[3 + position / 8] >> (position % 8)) & 1u) << bit);
                    }
                    channels[channel] = value;
                }
                ++stats_.frames;
                if (frame_) frame_(context_, channels, now_us);
            }
        } else {
            ++stats_.unknown_frames;
        }
        discard(total);
    }
}
} // namespace airstick
