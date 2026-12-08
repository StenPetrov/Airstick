#include "input_state.hpp"

namespace airstick {
void InputState::accept(const Channels& channels, int64_t now_us) {
    if (!have_frame_ || now_us - snapshot_.last_frame_us >= kTimeoutUs) {
        good_frames_ = 0;
        ++snapshot_.generation;
    }
    have_frame_ = true;
    snapshot_.last_frame_us = now_us;
    snapshot_.channels = channels;
    ++snapshot_.sequence;
    if (good_frames_ < kRecoveryFrames) ++good_frames_;
    snapshot_.state = good_frames_ >= kRecoveryFrames ? LinkState::Active : LinkState::Recovering;
    if (snapshot_.state == LinkState::Active) snapshot_.ever_active = true;
}
void InputState::invalid_frame() {
    // Corrupt frames never extend freshness. An active link tolerates short gaps.
    if (good_frames_ < kRecoveryFrames) good_frames_ = 0;
}
InputSnapshot InputState::sample(int64_t now_us) const {
    auto result = snapshot_;
    if (!have_frame_) result.state = LinkState::Waiting;
    else if (now_us - result.last_frame_us >= kTimeoutUs) result.state = LinkState::Lost;
    return result;
}
} // namespace airstick
