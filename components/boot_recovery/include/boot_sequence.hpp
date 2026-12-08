#pragma once
#include <cstdint>

namespace airstick {
class BootStore {
public:
    virtual ~BootStore() = default;
    // An absent key is represented by count=0 and success. All other errors fail.
    virtual bool read(uint32_t& count) = 0;
    virtual bool write(uint32_t count) = 0;
};
class BootSequence {
public:
    static constexpr int64_t kClearDelayUs = 2000000;
    bool begin(BootStore& store, int64_t (*clock)()) {
        uint32_t previous = 0;
        if (!store.read(previous) || previous > 3) { fault_ = true; return false; }
        count_ = previous + 1;
        if (count_ == 4) count_ = 0;
        if (!store.write(count_)) { fault_ = true; return false; }
        recovery_ = count_ == 3;
        clear_at_us_ = clock() + kClearDelayUs;
        clear_pending_ = true;
        return true;
    }
    void service(BootStore& store, int64_t now_us) {
        if (!clear_pending_ || now_us < clear_at_us_) return;
        clear_pending_ = false; // Never retry flash writes in a hot loop.
        clear_failed_ = !store.write(0);
    }
    bool recovery() const { return recovery_ || fault_; }
    bool fault() const { return fault_; }
    bool clear_failed() const { return clear_failed_; }
    uint32_t count() const { return count_; }
    int64_t clear_at_us() const { return clear_at_us_; }
private:
    uint32_t count_ = 0;
    int64_t clear_at_us_ = 0;
    bool recovery_ = false, fault_ = false, clear_pending_ = false, clear_failed_ = false;
};
} // namespace airstick
