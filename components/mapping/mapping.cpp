#include "mapping.hpp"
#include <algorithm>

namespace airstick {
namespace cfg = hid_config;
namespace {
uint32_t scale(uint32_t value, uint32_t in_max, uint32_t out_max) {
    return (value * out_max + in_max / 2) / in_max;
}
}
uint16_t Mapper::axis_value(uint16_t raw, const cfg::Axis& axis) {
    const uint32_t input = std::clamp(raw, axis.low, axis.high);
    uint32_t value;
    if (!axis.centered) value = scale(input - axis.low, axis.high - axis.low, cfg::kAxisMax);
    else if (input <= axis.center) value = scale(input - axis.low, axis.center - axis.low, cfg::kAxisCenter);
    else value = cfg::kAxisCenter + scale(input - axis.center, axis.high - axis.center, cfg::kAxisMax - cfg::kAxisCenter);
    if (axis.inverted) value = cfg::kAxisMax - value;
    return static_cast<uint16_t>(value);
}
Controls Mapper::failsafe() {
    Controls controls;
    for (std::size_t i = 0; i < cfg::kAxes.size(); ++i) controls.axes[i] = cfg::kAxes[i].failsafe;
    controls.buttons = cfg::kFailsafeButtons;
    return controls;
}
Controls Mapper::map(const Channels& channels) {
    Controls controls;
    for (std::size_t i = 0; i < cfg::kAxes.size(); ++i) controls.axes[i] = axis_value(channels[cfg::kAxes[i].channel], cfg::kAxes[i]);
    for (std::size_t i = 0; i < cfg::kSwitches.size(); ++i) {
        const auto& sw = cfg::kSwitches[i];
        const uint32_t value = std::clamp(channels[sw.channel], cfg::kSwitchLow, cfg::kSwitchHigh) - cfg::kSwitchLow;
        // Compare scaled integers without rounding the switch thresholds.
        const uint32_t u = value * 1000, span = cfg::kSwitchHigh - cfg::kSwitchLow;
        auto& position = positions_[i];
        if (u <= cfg::kLowEnter * span) position = Position::Low;
        else if (u >= cfg::kHighEnter * span) position = Position::High;
        else if ((position == Position::Low && u >= cfg::kLowExit * span) ||
                 (position == Position::High && u <= cfg::kHighExit * span)) position = Position::Center;
        if (position == Position::Low) controls.buttons |= static_cast<uint16_t>(1u << sw.low_button);
        else if (position == Position::High) controls.buttons |= static_cast<uint16_t>(1u << sw.high_button);
    }
    return controls;
}
cfg::Payload Mapper::serialize(const Controls& controls) {
    cfg::Payload bytes{};
    for (std::size_t i = 0; i < controls.axes.size(); ++i) {
        bytes[i * 2] = static_cast<uint8_t>(controls.axes[i]);
        bytes[i * 2 + 1] = static_cast<uint8_t>(controls.axes[i] >> 8);
    }
    for (std::size_t i = 0; i < cfg::kButtonBytes; ++i) bytes[cfg::kAxes.size() * 2 + i] = static_cast<uint8_t>(controls.buttons >> (i * 8));
    return bytes;
}
} // namespace airstick
