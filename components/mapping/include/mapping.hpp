#pragma once
#include "crsf.hpp"
#include "hid_config.hpp"

namespace airstick {
struct Controls {
    std::array<uint16_t, hid_config::kAxes.size()> axes{};
    uint16_t buttons = 0;
};
class Mapper {
public:
    Controls map(const Channels& channels);
    void reset() { positions_.fill(Position::Center); }
    static Controls failsafe();
    static uint16_t axis_value(uint16_t raw, const hid_config::Axis& axis);
    static hid_config::Payload serialize(const Controls& controls);
private:
    enum class Position { Low, Center, High };
    std::array<Position, hid_config::kSwitches.size()> positions_{};
};
} // namespace airstick
