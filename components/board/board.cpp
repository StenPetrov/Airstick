#include "board.hpp"
#include "board_config.hpp"
#include "crsf.hpp"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "led_strip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <atomic>

namespace airstick::board {
namespace {
namespace cfg = board_config;
constexpr auto kUart = static_cast<uart_port_t>(cfg::kUartNumber);
portMUX_TYPE input_lock = portMUX_INITIALIZER_UNLOCKED;
InputState input_state;
ParserStats published_stats;
ReceiverDiagnostics diagnostics;
QueueHandle_t uart_queue = nullptr;
led_strip_handle_t led = nullptr;
std::atomic<LedState> led_state{LedState::NoUsb};

void received(void*, const Channels& channels, int64_t now_us) {
    portENTER_CRITICAL(&input_lock);
    input_state.accept(channels, now_us);
    portEXIT_CRITICAL(&input_lock);
}
void invalid(void*, ParseError) {
    portENTER_CRITICAL(&input_lock);
    input_state.invalid_frame();
    portEXIT_CRITICAL(&input_lock);
}
void receive_task(void*) {
    CrsfParser parser(received, invalid, nullptr);
    uint8_t bytes[128];
    uart_event_t event;
    for (;;) {
        if (xQueueReceive(uart_queue, &event, pdMS_TO_TICKS(5))) {
            if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL ||
                event.type == UART_PARITY_ERR || event.type == UART_FRAME_ERR) {
                uart_flush_input(kUart);
                xQueueReset(uart_queue);
                parser.overflow();
                portENTER_CRITICAL(&input_lock);
                ++diagnostics.uart_errors;
                portEXIT_CRITICAL(&input_lock);
            } else if (event.type == UART_DATA) {
                std::size_t remaining = event.size;
                while (remaining) {
                    const auto requested = remaining < sizeof(bytes) ? remaining : sizeof(bytes);
                    const int size = uart_read_bytes(kUart, bytes, requested, 0);
                    if (size <= 0) break;
                    const auto now = esp_timer_get_time();
                    parser.feed(bytes, static_cast<std::size_t>(size), now);
                    portENTER_CRITICAL(&input_lock);
                    diagnostics.bytes += static_cast<uint32_t>(size);
                    diagnostics.last_byte_us = now;
                    for (int i = 0; i < size && i < 16; ++i) diagnostics.recent_bytes[i] = bytes[i];
                    portEXIT_CRITICAL(&input_lock);
                    remaining -= static_cast<std::size_t>(size);
                }
            }
        }
        parser.expire(esp_timer_get_time());
        portENTER_CRITICAL(&input_lock);
        published_stats = parser.stats();
        portEXIT_CRITICAL(&input_lock);
    }
}
void led_task(void*) {
    uint32_t previous_color = 0xFFFFFFFF;
    for (;;) {
        const auto state = led_state.load();
        const int64_t time_ms = esp_timer_get_time() / 1000;
        uint8_t red = 0, green = 0, blue = 0;
        const bool slow = (time_ms / 500) % 2 == 0;
        switch (state) {
            case LedState::Fault: if ((time_ms / 100) % 2 == 0) red = cfg::kLedBrightness; break;
            case LedState::Recovery: red = blue = cfg::kLedBrightness; break;
            case LedState::NoUsb: if (slow) blue = cfg::kLedBrightness; break;
            case LedState::Waiting: if (slow) { red = cfg::kLedBrightness; green = cfg::kLedBrightness / 2; } break;
            case LedState::Active: green = cfg::kLedBrightness; break;
            case LedState::Lost: if (slow) red = cfg::kLedBrightness; break;
            case LedState::Suspended: break;
        }
        const uint32_t color = (uint32_t(red) << 16) | (uint32_t(green) << 8) | blue;
        if (color != previous_color) {
            if (led_strip_set_pixel(led, 0, red, green, blue) != ESP_OK || led_strip_refresh(led) != ESP_OK) {
                ESP_LOGE("board", "LED update failed; input/programming remain available");
                vTaskDelete(nullptr);
            }
            previous_color = color;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
}
esp_err_t start_led() {
    if constexpr (!cfg::kLedEnabled) return ESP_OK;
    led_strip_config_t config{};
    config.strip_gpio_num = cfg::kLedPin;
    config.max_leds = 1;
    config.led_model = LED_MODEL_WS2812;
    config.color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB;
    led_strip_rmt_config_t rmt{};
    rmt.clk_src = RMT_CLK_SRC_DEFAULT;
    rmt.resolution_hz = 10000000;
    const auto result = led_strip_new_rmt_device(&config, &rmt, &led);
    if (result != ESP_OK) return result;
    if (xTaskCreate(led_task, "status_led", 3072, nullptr, 1, nullptr) != pdPASS) {
        led_strip_del(led); led = nullptr; return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
void set_led(LedState state) { led_state.store(state); }
esp_err_t start_receiver() {
    uart_config_t config{};
    config.baud_rate = cfg::kBaudRate;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_DEFAULT;
    auto result = uart_param_config(kUart, &config);
    if (result != ESP_OK) return result;
    result = uart_set_pin(kUart, UART_PIN_NO_CHANGE, cfg::kReceiverRxPin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (result != ESP_OK) return result;
    result = uart_driver_install(kUart, cfg::kUartBufferSize, 0, 32, &uart_queue, 0);
    if (result != ESP_OK) return result;
    // Low RX FIFO threshold and a short idle timeout reduce packet-to-task delay.
    result = uart_set_rx_full_threshold(kUart, 26);
    if (result == ESP_OK) result = uart_set_rx_timeout(kUart, 2);
    if (result != ESP_OK) { uart_driver_delete(kUart); return result; }
    if (xTaskCreate(receive_task, "crsf_rx", 4096, nullptr, 8, nullptr) != pdPASS) {
        uart_driver_delete(kUart); return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
InputSnapshot input(int64_t now_us) {
    portENTER_CRITICAL(&input_lock);
    const auto result = input_state.sample(now_us);
    portEXIT_CRITICAL(&input_lock);
    return result;
}
ParserStats parser_stats() {
    portENTER_CRITICAL(&input_lock);
    const auto result = published_stats;
    portEXIT_CRITICAL(&input_lock);
    return result;
}
ReceiverDiagnostics receiver_diagnostics() {
    portENTER_CRITICAL(&input_lock);
    const auto result = diagnostics;
    portEXIT_CRITICAL(&input_lock);
    return result;
}
} // namespace airstick::board
