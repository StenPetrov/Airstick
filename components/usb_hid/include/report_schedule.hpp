#pragma once
#include "hid_config.hpp"

namespace airstick {
// Host-independent latest-state scheduling. Only mark a report sent when USB accepts it.
class ReportSchedule {
public:
    bool due(const hid_config::Payload& payload, int64_t now_us, uint8_t idle_4ms, uint32_t epoch) const {
        if (!sent_) return true;
        if (now_us - sent_at_us_ < hid_config::kServiceIntervalUs) return false;
        return epoch != epoch_ || payload != previous_ ||
               (idle_4ms != 0 && now_us - sent_at_us_ >= int64_t(idle_4ms) * 4000);
    }
    void sent(const hid_config::Payload& payload, int64_t now_us, uint32_t epoch) {
        previous_ = payload; sent_at_us_ = now_us; epoch_ = epoch; sent_ = true;
    }
private:
    hid_config::Payload previous_{};
    int64_t sent_at_us_ = 0;
    uint32_t epoch_ = 0;
    bool sent_ = false;
};
}
