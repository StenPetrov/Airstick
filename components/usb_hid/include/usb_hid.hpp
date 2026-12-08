#pragma once
#include "hid_config.hpp"
#include "esp_err.h"

namespace airstick::usb_hid {
esp_err_t start();
bool mounted();
bool suspended();
void service(const hid_config::Payload& payload, int64_t now_us, bool force_report = false);
uint32_t sent_reports();
}
