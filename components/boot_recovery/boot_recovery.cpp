#include "boot_recovery.hpp"
#include "boot_sequence.hpp"
#include "Preferences.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <atomic>
#include <limits>

namespace airstick::boot_recovery {
namespace {
constexpr char kNamespace[] = "airstick_boot";
constexpr char kKey[] = "boot_count";
constexpr char kTag[] = "boot_recovery";
std::atomic<bool> clear_error{false};
BootSequence sequence;
class PreferencesStore final : public BootStore {
public:
    bool read(uint32_t& count) override {
        Preferences prefs;
        if (!prefs.begin(kNamespace, false)) return false;
        // Preferences::isKey conflates missing keys and read failures. Probe
        // the NVS status so only a genuinely absent key starts at zero.
        nvs_handle_t handle;
        if (nvs_open(kNamespace, NVS_READONLY, &handle) != ESP_OK) {
            prefs.end();
            return false;
        }
        uint32_t probe = 0;
        const auto status = nvs_get_u32(handle, kKey, &probe);
        nvs_close(handle);
        bool ok = true;
        if (status == ESP_ERR_NVS_NOT_FOUND) count = 0;
        else if (status != ESP_OK || prefs.getType(kKey) != PT_U32) ok = false;
        else {
            count = prefs.getUInt(kKey, std::numeric_limits<uint32_t>::max());
            ok = count <= 3;
        }
        prefs.end();
        return ok;
    }
    bool write(uint32_t count) override {
        Preferences prefs;
        if (!prefs.begin(kNamespace, false)) return false;
        const bool ok = prefs.putUInt(kKey, count) == sizeof(uint32_t);
        prefs.end();
        return ok;
    }
};
PreferencesStore store;
void clear_task(void*) {
    while (esp_timer_get_time() < sequence.clear_at_us()) {
        const auto remaining = sequence.clear_at_us() - esp_timer_get_time();
        vTaskDelay(pdMS_TO_TICKS(static_cast<uint32_t>(remaining > 0 ? remaining / 1000 + 1 : 1)));
    }
    sequence.service(store, esp_timer_get_time());
    clear_error.store(sequence.clear_failed());
    if (sequence.clear_failed()) ESP_LOGE(kTag, "NVS counter clear failed; saved count retained");
    else ESP_LOGI(kTag, "Counter cleared; current boot mode unchanged");
    vTaskDelete(nullptr);
}
}
Result start() {
    // Deliberately do not erase NVS on initialization errors.
    const auto result = nvs_flash_init();
    if (result != ESP_OK || !sequence.begin(store, esp_timer_get_time)) {
        ESP_LOGE(kTag, "Counter initialization failed (%s); leaving USB programming available", esp_err_to_name(result));
        return {true, true, 0};
    }
    const Result decision{sequence.recovery(), false, sequence.count()};
    if (xTaskCreate(clear_task, "boot_clear", 3072, nullptr, 2, nullptr) != pdPASS) {
        ESP_LOGE(kTag, "Cannot create counter clear task");
        return {true, true, sequence.count()};
    }
    ESP_LOGI(kTag, "Boot count %lu; %s", static_cast<unsigned long>(decision.count), decision.recovery ? "programming recovery" : "HID");
    return decision;
}
bool clear_failed() { return clear_error.load(); }
} // namespace airstick::boot_recovery
