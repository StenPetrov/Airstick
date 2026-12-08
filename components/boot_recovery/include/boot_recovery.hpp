#pragma once
#include <cstdint>

namespace airstick::boot_recovery {
struct Result { bool recovery; bool fault; uint32_t count; };
// Call before any USB-OTG or peripheral initialization. Starts the one-shot clear task.
Result start();
bool clear_failed();
}
