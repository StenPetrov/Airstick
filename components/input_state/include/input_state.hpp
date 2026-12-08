#pragma once
#include "crsf.hpp"

namespace airstick {
enum class LinkState { Waiting, Recovering, Active, Lost };
struct InputSnapshot {
    Channels channels{};
    LinkState state = LinkState::Waiting;
    bool ever_active = false;
    int64_t last_frame_us = 0;
    uint32_t generation = 0;
    uint32_t sequence = 0;
};
class InputState {
public:
    static constexpr int64_t kTimeoutUs = 250000;
    static constexpr unsigned kRecoveryFrames = 3;
    void accept(const Channels& channels, int64_t now_us);
    void invalid_frame();
    InputSnapshot sample(int64_t now_us) const;
private:
    InputSnapshot snapshot_{};
    unsigned good_frames_ = 0;
    bool have_frame_ = false;
};
} // namespace airstick
