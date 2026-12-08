#include "usb_hid.hpp"
#include "mapping.hpp"
#include "report_schedule.hpp"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "esp_mac.h"
#include "board.hpp"
#include "board_config.hpp"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>

namespace {
namespace cfg = airstick::hid_config;
portMUX_TYPE report_lock = portMUX_INITIALIZER_UNLOCKED;
cfg::Payload current = airstick::Mapper::serialize(airstick::Mapper::failsafe());
std::atomic<bool> is_mounted{false}, is_suspended{false};
std::atomic<uint8_t> idle_rate{0};
std::atomic<uint32_t> epoch{0};
uint32_t report_count = 0;
airstick::ReportSchedule schedule;
char serial_number[40]{};
const char language[] = {static_cast<char>(cfg::lo(cfg::kLanguageId)), static_cast<char>(cfg::hi(cfg::kLanguageId)), 0};
const char* strings[] = {language, cfg::kManufacturer, cfg::kProductName, serial_number, cfg::kInterfaceName};

void device_event(tinyusb_event_t* event, void*) {
    switch (event->id) {
        case TINYUSB_EVENT_ATTACHED: is_mounted.store(true); is_suspended.store(false); ++epoch; break;
        case TINYUSB_EVENT_DETACHED: is_mounted.store(false); is_suspended.store(false); idle_rate.store(0); ++epoch; break;
        case TINYUSB_EVENT_SUSPENDED: is_suspended.store(true); break;
        case TINYUSB_EVENT_RESUMED: is_suspended.store(false); ++epoch; break;
        default: break;
    }
}
}
extern "C" uint8_t const* tud_hid_descriptor_report_cb(uint8_t instance) {
    return instance == 0 ? cfg::kReportDescriptor.data() : nullptr;
}
extern "C" uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
    hid_report_type_t report_type, uint8_t* buffer, uint16_t requested) {
    if (instance == 0 && report_id == cfg::kDiagnosticReportId && report_type == HID_REPORT_TYPE_FEATURE) {
        const auto d = airstick::board::receiver_diagnostics();
        const auto s = airstick::board::parser_stats();
        const auto now = esp_timer_get_time();
        std::array<uint8_t, cfg::kDiagnosticPayloadSize> data{};
        data[0] = 1; // Diagnostic format version.
        data[1] = airstick::board_config::kReceiverRxPin;
        data[2] = static_cast<uint8_t>(airstick::board::input(now).state);
        const uint32_t fields[] = {d.bytes, s.frames, s.crc_errors, s.length_errors,
            s.timeouts, s.discarded_bytes, s.unknown_frames, s.overflows, d.uart_errors,
            d.bytes ? static_cast<uint32_t>((now - d.last_byte_us) / 1000) : UINT32_MAX};
        for (std::size_t i = 0; i < 10; ++i)
            for (unsigned b = 0; b < 4; ++b) data[3 + i * 4 + b] = static_cast<uint8_t>(fields[i] >> (8 * b));
        std::copy(d.recent_bytes.begin(), d.recent_bytes.end(), data.begin() + 43);
        const auto uptime = static_cast<uint32_t>(now / 1000);
        for (unsigned b = 0; b < 4; ++b) data[59 + b] = static_cast<uint8_t>(uptime >> (8 * b));
        const auto size = std::min<std::size_t>(requested, data.size());
        std::memcpy(buffer, data.data(), size);
        return static_cast<uint16_t>(size);
    }
    if (instance != 0 || report_id != cfg::kReportId || report_type != HID_REPORT_TYPE_INPUT) return 0;
    const auto size = std::min<std::size_t>(requested, current.size());
    portENTER_CRITICAL(&report_lock);
    std::memcpy(buffer, current.data(), size);
    portEXIT_CRITICAL(&report_lock);
    return static_cast<uint16_t>(size);
}
extern "C" void tud_hid_set_report_cb(uint8_t, uint8_t, hid_report_type_t, uint8_t const*, uint16_t) {
    // No writable state: diagnostic feature writes and output reports are ignored.
}
extern "C" bool tud_hid_set_idle_cb(uint8_t instance, uint8_t rate) {
    if (instance != 0) return false;
    idle_rate.store(rate);
    return true;
}
namespace airstick::usb_hid {
esp_err_t start() {
    static_assert(CONFIG_TINYUSB_HID_COUNT == 1, "Airstick requires one HID interface");
    static_assert(cfg::kPayloadSize + 1 <= CFG_TUD_HID_EP_BUFSIZE);
    static_assert(sizeof(tusb_desc_device_t) == cfg::kDeviceDescriptor.size());
    uint8_t mac[6]{};
    const auto result = esp_read_mac(mac, ESP_MAC_WIFI_STA);
    if (result != ESP_OK) return result;
    std::snprintf(serial_number, sizeof(serial_number), "%s%02X%02X%02X%02X%02X%02X", cfg::kSerialPrefix,
        mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    tinyusb_config_t config = TINYUSB_DEFAULT_CONFIG();
    config.descriptor.device = reinterpret_cast<const tusb_desc_device_t*>(cfg::kDeviceDescriptor.data());
    config.descriptor.full_speed_config = cfg::kConfigurationDescriptor.data();
    config.descriptor.string = strings;
    config.descriptor.string_count = sizeof(strings) / sizeof(strings[0]);
    config.task.size = 4096;
    config.task.priority = 7;
    config.event_cb = device_event;
    return tinyusb_driver_install(&config);
}
bool mounted() { return is_mounted.load(); }
bool suspended() { return is_suspended.load(); }
void service(const cfg::Payload& payload, int64_t now_us, bool force_report) {
    portENTER_CRITICAL(&report_lock);
    current = payload;
    portEXIT_CRITICAL(&report_lock);
    if (force_report) ++epoch;
    if (!mounted() || suspended()) return;
    const auto current_epoch = epoch.load();
    if (schedule.due(payload, now_us, idle_rate.load(), current_epoch) && tud_hid_ready() &&
        tud_hid_report(cfg::kReportId, payload.data(), static_cast<uint16_t>(payload.size()))) {
        schedule.sent(payload, now_us, current_epoch);
        ++report_count;
    }
}
uint32_t sent_reports() { return report_count; }
} // namespace airstick::usb_hid
