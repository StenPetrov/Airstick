#include "board.hpp"
#include "boot_recovery.hpp"
#include "mapping.hpp"
#include "usb_hid.hpp"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
constexpr char kTag[] = "airstick";
[[noreturn]] void idle_recovery(bool fault) {
    for (;;) {
        airstick::board::set_led(fault || airstick::boot_recovery::clear_failed() ?
            airstick::board::LedState::Fault : airstick::board::LedState::Recovery);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
}
extern "C" void app_main() {
    using namespace airstick;
    // Preferences does not need initArduino(); avoid eager Arduino USB startup.
    const auto boot = boot_recovery::start();
    const auto led_result = board::start_led();
    if (led_result != ESP_OK) ESP_LOGE(kTag, "LED unavailable: %s", esp_err_to_name(led_result));
    if (boot.recovery) idle_recovery(boot.fault);

    auto result = board::start_receiver();
    if (result != ESP_OK) {
        ESP_LOGE(kTag, "UART initialization failed: %s", esp_err_to_name(result));
        idle_recovery(true);
    }
    result = usb_hid::start();
    if (result != ESP_OK) {
        // A failed USB initialization can have partially claimed the PHY.
        ESP_LOGE(kTag, "HID initialization failed: %s; use BOOT/RESET if programming USB is absent", esp_err_to_name(result));
        idle_recovery(true);
    }
    ESP_LOGI(kTag, "HID %s ready; waiting for receiver", hid_config::kProductName);

    Mapper mapper;
    vTaskPrioritySet(nullptr, 6);
    bool previously_active = false;
    uint32_t generation = 0;
    auto previous_state = LinkState::Waiting;
    TickType_t wake = xTaskGetTickCount();
    int64_t next_diagnostic_us = 0;
    for (;;) {
        const auto now = esp_timer_get_time();
        const auto input = board::input(now);
        const bool active = input.state == LinkState::Active;
        if (!active || generation != input.generation) mapper.reset();
        const auto controls = active ? mapper.map(input.channels) : Mapper::failsafe();
        usb_hid::service(Mapper::serialize(controls), now, active != previously_active);
        previously_active = active;
        generation = input.generation;

        board::LedState led_state;
        if (usb_hid::suspended()) led_state = board::LedState::Suspended;
        else if (boot_recovery::clear_failed()) led_state = board::LedState::Fault;
        else if (!usb_hid::mounted()) led_state = board::LedState::NoUsb;
        else if (active) led_state = board::LedState::Active;
        else if (input.ever_active) led_state = board::LedState::Lost;
        else led_state = board::LedState::Waiting;
        board::set_led(led_state);

        if (input.state != previous_state) {
            ESP_LOGI(kTag, "Input state %d -> %d", static_cast<int>(previous_state), static_cast<int>(input.state));
            previous_state = input.state;
        }
        if (now >= next_diagnostic_us) {
            next_diagnostic_us = now + 5000000;
            const auto stats = board::parser_stats();
            ESP_LOGD(kTag, "RC frames=%lu CRC=%lu length=%lu overflow=%lu HID reports=%lu",
                static_cast<unsigned long>(stats.frames), static_cast<unsigned long>(stats.crc_errors),
                static_cast<unsigned long>(stats.length_errors), static_cast<unsigned long>(stats.overflows),
                static_cast<unsigned long>(usb_hid::sent_reports()));
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(1));
    }
}
