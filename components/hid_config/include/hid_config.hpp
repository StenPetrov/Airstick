#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// The single source of truth for the USB device and channel mapping.
// Changing this contract can invalidate saved bindings in host applications.
namespace airstick::hid_config {
inline constexpr char kManufacturer[] = "Airstick Project";
inline constexpr char kProductName[] = "Airstick";
inline constexpr char kInterfaceName[] = "Airstick Joystick";
inline constexpr char kSerialPrefix[] = "AS-"; // Followed by the ESP base MAC, uppercase hex.
// TinyUSB's example identity, for local prototype testing only. This is not an
// allocated production identity. Replace both constants before distribution.
inline constexpr uint16_t kVendorId = 0xCAFE;
inline constexpr uint16_t kProductId = 0x4004; // TinyUSB example HID-only PID.
inline constexpr uint16_t kDeviceVersion = 0x0100;
inline constexpr uint16_t kUsbVersion = 0x0200;
inline constexpr uint16_t kLanguageId = 0x0409;
inline constexpr uint8_t kDeviceClass = 0; // Class defined at interface level.
inline constexpr uint8_t kControlEndpointSize = 64;
inline constexpr uint8_t kInterfaceNumber = 0;
inline constexpr uint8_t kInputEndpoint = 0x81;
inline constexpr uint8_t kEndpointSize = 32;
inline constexpr uint8_t kPollIntervalMs = 1;
inline constexpr uint16_t kMaxPowerMa = 250; // Prototype budget; measure including RP2.
inline constexpr bool kRemoteWake = false;
inline constexpr uint8_t kReportId = 1;
inline constexpr uint8_t kDiagnosticReportId = 2;
inline constexpr uint8_t kDiagnosticPayloadSize = 63;
inline constexpr uint8_t kUsagePage = 0x01; // Generic Desktop
inline constexpr uint8_t kApplicationUsage = 0x04; // Joystick
inline constexpr uint32_t kServiceIntervalUs = 1000;
inline constexpr uint16_t kAxisMax = 65535;
inline constexpr uint16_t kAxisCenter = 32768;
inline constexpr uint8_t kAxisBits = 16;

struct Axis {
    uint8_t channel; // Zero-based CRSF channel.
    uint8_t usage;
    uint16_t low, center, high;
    bool centered;
    bool inverted;
    uint16_t failsafe;
};
inline constexpr std::array<Axis, 8> kAxes{{
    {0, 0x30, 172, 992, 1811, true,  false, kAxisCenter}, // X / roll
    {1, 0x31, 172, 992, 1811, true,  false, kAxisCenter}, // Y / pitch
    {2, 0x32, 172, 992, 1811, false, false, 0},           // Z / throttle
    {3, 0x33, 172, 992, 1811, true,  false, kAxisCenter}, // Rx / yaw
    {4, 0x34, 172, 992, 1811, true,  false, kAxisCenter}, // Ry / aux
    {5, 0x35, 172, 992, 1811, true,  false, kAxisCenter}, // Rz / aux
    {6, 0x36, 172, 992, 1811, true,  false, kAxisCenter}, // Slider / browser axis 6
    {7, 0x37, 172, 992, 1811, true,  false, kAxisCenter}, // Dial / browser axis 7
}};
struct Switch {
    uint8_t channel, low_button, high_button; // Buttons are zero-based bit numbers.
};
inline constexpr std::array<Switch, 8> kSwitches{{
    {8, 0, 1}, {9, 2, 3}, {10, 4, 5}, {11, 6, 7},
    {12, 8, 9}, {13, 10, 11}, {14, 12, 13}, {15, 14, 15},
}};
inline constexpr uint8_t kButtonCount = 16;
inline constexpr uint16_t kSwitchLow = 172, kSwitchHigh = 1811;
// Thresholds expressed in per-mille of the input range.
inline constexpr uint16_t kLowEnter = 300, kLowExit = 350;
inline constexpr uint16_t kHighExit = 650, kHighEnter = 700;
inline constexpr uint16_t kFailsafeButtons = 0;
inline constexpr std::size_t kButtonBytes = (kButtonCount + 7) / 8;
inline constexpr std::size_t kPayloadSize = kAxes.size() * (kAxisBits / 8) + kButtonBytes;
inline constexpr std::size_t kWireReportSize = kPayloadSize + 1;
using Payload = std::array<uint8_t, kPayloadSize>;

constexpr bool valid() {
    if (kAxes.empty() || kAxes.size() > 8 || kButtonCount == 0 || kButtonCount > 16 ||
        kSwitchLow >= kSwitchHigh || kWireReportSize > kEndpointSize ||
        !(kLowEnter < kLowExit && kLowExit < kHighExit && kHighExit < kHighEnter && kHighEnter <= 1000)) return false;
    uint32_t used_buttons = 0;
    uint32_t used_axes = 0;
    for (const auto& axis : kAxes) {
        if (axis.channel >= 16 || !(axis.low < axis.center && axis.center < axis.high) || axis.high > 2047) return false;
        // Chromium maps Generic Desktop usages to axis slots. Duplicate usages
        // collapse separate fields even when the raw report contains both.
        if (axis.usage < 0x30 || axis.usage > 0x37) return false;
        const auto bit = 1u << (axis.usage - 0x30);
        if (used_axes & bit) return false;
        used_axes |= bit;
    }
    for (const auto& sw : kSwitches) {
        if (sw.channel >= 16 || sw.low_button >= kButtonCount || sw.high_button >= kButtonCount || sw.low_button == sw.high_button) return false;
        const uint32_t bits = (1u << sw.low_button) | (1u << sw.high_button);
        if (used_buttons & bits) return false;
        used_buttons |= bits;
    }
    return true;
}
static_assert(valid(), "Invalid HID configuration");
static_assert(kReportId != 0 && kMaxPowerMa <= 500 && kMaxPowerMa % 2 == 0);

// Generate all report fields from the same schema used by the serializer.
inline constexpr auto kReportDescriptor = [] {
    std::array<uint8_t, 58 + 2 * kAxes.size() + (kButtonCount % 8 ? 4 : 0)> bytes{};
    std::size_t n = 0;
    const auto byte = [&](uint8_t b) { bytes[n++] = b; };
    const auto item = [&](uint8_t tag, uint8_t value) { byte(tag); byte(value); };
    item(0x05, kUsagePage); item(0x09, kApplicationUsage); item(0xA1, 0x01);
    item(0x85, kReportId);
    for (const auto& axis : kAxes) item(0x09, axis.usage);
    item(0x15, 0x00); // logical min = 0
    byte(0x27); byte(0xFF); byte(0xFF); byte(0); byte(0); // unsigned max 65535
    item(0x75, kAxisBits); item(0x95, static_cast<uint8_t>(kAxes.size())); item(0x81, 0x02);
    item(0x05, 0x09); item(0x19, 1); item(0x29, kButtonCount);
    item(0x15, 0); item(0x25, 1); item(0x75, 1); item(0x95, kButtonCount); item(0x81, 0x02);
    if constexpr (kButtonCount % 8) {
        item(0x95, static_cast<uint8_t>(kButtonBytes * 8 - kButtonCount)); item(0x81, 0x03);
    }
    // Read-only vendor feature, inside the same joystick collection.
    item(0x85, kDiagnosticReportId);
    byte(0x06); byte(0x00); byte(0xFF); // Vendor usage page 0xFF00
    item(0x09, 1); item(0x15, 0);
    byte(0x26); byte(0xFF); byte(0); // byte values 0..255
    item(0x75, 8); item(0x95, kDiagnosticPayloadSize); item(0xB1, 0x02);
    item(0x85, kReportId);
    byte(0xC0);
    return bytes;
}();
constexpr uint8_t lo(uint16_t value) { return static_cast<uint8_t>(value); }
constexpr uint8_t hi(uint16_t value) { return static_cast<uint8_t>(value >> 8); }
inline constexpr std::array<uint8_t, 18> kDeviceDescriptor{{
    18, 1, lo(kUsbVersion), hi(kUsbVersion), kDeviceClass, 0, 0, kControlEndpointSize,
    lo(kVendorId), hi(kVendorId), lo(kProductId), hi(kProductId), lo(kDeviceVersion), hi(kDeviceVersion),
    1, 2, 3, 1 // manufacturer, product, serial, one configuration
}};
inline constexpr std::array<uint8_t, 34> kConfigurationDescriptor{{
    9, 2, 34, 0, 1, 1, 0, static_cast<uint8_t>(0x80 | (kRemoteWake ? 0x20 : 0)), static_cast<uint8_t>(kMaxPowerMa / 2),
    9, 4, kInterfaceNumber, 0, 1, 3, 0, 0, 4, // HID interface, no boot protocol
    9, 0x21, 0x11, 0x01, 0, 1, 0x22, lo(static_cast<uint16_t>(kReportDescriptor.size())), hi(static_cast<uint16_t>(kReportDescriptor.size())),
    7, 5, kInputEndpoint, 3, kEndpointSize, 0, kPollIntervalMs
}};
} // namespace airstick::hid_config
