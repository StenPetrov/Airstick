#pragma once
#include <cstddef>
#include <cstdint>

// TENSTAR ESP32-S3-Zero candidates: confirm against the physical board before wiring.
namespace airstick::board_config {
inline constexpr int kUartNumber = 1;
inline constexpr int kReceiverRxPin = 4; // RP2 TX -> GPIO4; RP2 RX unused.
inline constexpr uint32_t kBaudRate = 420000;
inline constexpr std::size_t kUartBufferSize = 2048;
inline constexpr int kLedPin = 21; // One WS2812, GRB order.
inline constexpr uint8_t kLedBrightness = 20;
inline constexpr bool kLedEnabled = true;
static_assert(kReceiverRxPin != 19 && kReceiverRxPin != 20 && kReceiverRxPin != kLedPin);
}
