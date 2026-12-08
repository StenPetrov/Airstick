#pragma once
#include "input_state.hpp"
#include "esp_err.h"

namespace airstick::board {
enum class LedState { Fault, Recovery, NoUsb, Waiting, Active, Lost, Suspended };
esp_err_t start_led();
void set_led(LedState state);
esp_err_t start_receiver();
InputSnapshot input(int64_t now_us);
ParserStats parser_stats();
struct ReceiverDiagnostics {
    uint32_t bytes = 0, uart_errors = 0;
    int64_t last_byte_us = 0;
    std::array<uint8_t, 16> recent_bytes{};
};
ReceiverDiagnostics receiver_diagnostics();
}
