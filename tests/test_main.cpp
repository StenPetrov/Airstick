#include "crsf.hpp"
#include "input_state.hpp"
#include "mapping.hpp"
#include "boot_sequence.hpp"
#include "report_schedule.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace airstick;
namespace cfg = hid_config;
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(std::string(__func__) + ": " + #condition); } while (false)

namespace {
// Independent accumulator packer: the production decoder extracts individual bits.
std::vector<uint8_t> packet(const Channels& channels) {
    std::vector<uint8_t> bytes{0xC8, 24, 0x16};
    uint32_t accumulator = 0;
    unsigned bits = 0;
    for (auto value : channels) {
        accumulator |= uint32_t(value) << bits;
        bits += 11;
        while (bits >= 8) {
            bytes.push_back(static_cast<uint8_t>(accumulator));
            accumulator >>= 8;
            bits -= 8;
        }
    }
    bytes.push_back(CrsfParser::crc8(bytes.data() + 2, bytes.size() - 2));
    return bytes;
}
struct Capture {
    std::vector<Channels> channels;
    unsigned errors = 0;
    static void frame(void* self, const Channels& value, int64_t) { static_cast<Capture*>(self)->channels.push_back(value); }
    static void error(void* self, ParseError) { ++static_cast<Capture*>(self)->errors; }
};
Channels center() { Channels result; result.fill(992); return result; }

void parser_vectors() {
    constexpr uint8_t text[] = {'1','2','3','4','5','6','7','8','9'};
    CHECK(CrsfParser::crc8(text, sizeof(text)) == 0xBC); // CRC-8/DVB-S2 check vector.
    // Independent bit packing exercises all sixteen channel boundaries.
    Channels channels{172,992,1811,0,2047,1,1023,1024,501,750,1001,1250,1501,1750,2001,42};
    const auto frame = packet(channels);
    CHECK(frame.size() == 26);
    for (std::size_t split = 0; split <= frame.size(); ++split) {
        Capture capture;
        CrsfParser parser(Capture::frame, Capture::error, &capture);
        parser.feed(frame.data(), split, 100);
        parser.feed(frame.data() + split, frame.size() - split, 200);
        CHECK(capture.channels.size() == 1);
        CHECK(capture.channels[0] == channels);
    }
    Capture capture;
    CrsfParser parser(Capture::frame, Capture::error, &capture);
    for (const auto byte : frame) parser.feed(&byte, 1, 300);
    parser.feed(frame.data(), frame.size(), 400);
    CHECK(capture.channels.size() == 2);
    CHECK(capture.channels[1] == channels);
}
void parser_faults() {
    const auto channels = center();
    const auto frame = packet(channels);
    Capture capture;
    CrsfParser parser(Capture::frame, Capture::error, &capture);
    const uint8_t noise[]{0xFF,0xC8,0xFF,0xC8,0};
    parser.feed(noise, sizeof(noise), 0);
    auto corrupt = frame;
    corrupt.back() ^= 0x80;
    parser.feed(corrupt.data(), corrupt.size(), 1);
    CHECK(capture.channels.empty());
    parser.feed(frame.data(), frame.size(), 2);
    parser.expire(20000);
    CHECK(!capture.channels.empty());
    CHECK(capture.channels.back() == channels);
    CHECK(parser.stats().crc_errors > 0);
    CHECK(parser.stats().length_errors > 0);

    Capture truncated;
    CrsfParser partial(Capture::frame, Capture::error, &truncated);
    const uint8_t false_start[]{0xC8, 62, 0x16};
    partial.feed(false_start, sizeof(false_start), 0);
    partial.feed(frame.data(), frame.size(), 1);
    CHECK(truncated.channels.empty());
    partial.expire(10001);
    CHECK(truncated.channels.size() == 1);
    CHECK(truncated.channels[0] == channels);
    partial.overflow();
    partial.feed(frame.data(), frame.size(), 20000);
    CHECK(truncated.channels.size() == 2);

    auto unknown = frame; unknown[2] = 0x14;
    unknown.back() = CrsfParser::crc8(unknown.data()+2, unknown.size()-3);
    partial.feed(unknown.data(), unknown.size(), 20001);
    CHECK(truncated.channels.size() == 2);
    CHECK(partial.stats().unknown_frames == 1);
    std::vector<uint8_t> short_rc{0xC8,2,0x16,CrsfParser::crc8(&frame[2],1)};
    partial.feed(short_rc.data(), short_rc.size(), 20002);
    CHECK(truncated.channels.size() == 2);
}
void parser_fuzz() {
    std::mt19937 random(0xA1571C);
    for (int run = 0; run < 1000; ++run) {
        Capture capture;
        CrsfParser parser(Capture::frame, Capture::error, &capture);
        std::array<uint8_t, 193> noise{};
        for (auto& byte : noise) byte = static_cast<uint8_t>(random());
        parser.feed(noise.data(), noise.size(), 0);
        parser.expire(20000);
        Channels values{};
        for (auto& value : values) value = static_cast<uint16_t>(random() & 2047);
        const auto frame = packet(values);
        parser.feed(frame.data(), frame.size(), 30000);
        parser.expire(50000);
        CHECK(!capture.channels.empty());
        CHECK(capture.channels.back() == values);
    }
}
void mapping_ranges() {
    for (const auto& axis : cfg::kAxes) {
        CHECK(Mapper::axis_value(0, axis) == 0);
        CHECK(Mapper::axis_value(axis.low, axis) == 0);
        CHECK(Mapper::axis_value(axis.high, axis) == 65535);
        CHECK(Mapper::axis_value(2047, axis) == 65535);
        if (axis.centered) CHECK(Mapper::axis_value(axis.center, axis) == 32768);
        uint16_t previous = 0;
        for (uint16_t raw = 0; raw <= 2047; ++raw) {
            const auto value = Mapper::axis_value(raw, axis);
            CHECK(value >= previous); previous = value;
        }
    }
    auto reversed = cfg::kAxes[0]; reversed.inverted = true;
    CHECK(Mapper::axis_value(172, reversed) == 65535);
    CHECK(Mapper::axis_value(1811, reversed) == 0);
    auto asymmetric = cfg::kAxes[0]; asymmetric.center = 500;
    CHECK(Mapper::axis_value(500, asymmetric) == 32768);
    Mapper mapper;
    auto channels = center();
    const auto baseline = mapper.map(channels);
    for (std::size_t i = 0; i < 8; ++i) {
        auto changed = channels; changed[i] = 1811;
        const auto result = mapper.map(changed);
        for (std::size_t j = 0; j < 8; ++j) CHECK(result.axes[j] == (i == j ? 65535 : baseline.axes[j]));
    }
    const auto safe = Mapper::failsafe();
    CHECK(safe.buttons == 0 && safe.axes[2] == 0);
    CHECK(safe.axes[0] == 32768 && safe.axes[7] == 32768);
}
uint16_t switch_input(unsigned permille) {
    return static_cast<uint16_t>(cfg::kSwitchLow + (cfg::kSwitchHigh - cfg::kSwitchLow) * permille / 1000);
}
void switches() {
    Mapper mapper;
    auto channels = center();
    CHECK(mapper.map(channels).buttons == 0);
    for (std::size_t i = 0; i < 8; ++i) {
        mapper.reset(); channels = center(); channels[8+i] = 172;
        CHECK(mapper.map(channels).buttons == (1u << (2*i)));
        channels[8+i] = 1811;
        CHECK(mapper.map(channels).buttons == (1u << (2*i+1)));
        channels[8+i] = 992;
        CHECK(mapper.map(channels).buttons == 0);
    }
    channels = center(); channels[8] = switch_input(290);
    CHECK(mapper.map(channels).buttons == 1);
    channels[8] = switch_input(330); CHECK(mapper.map(channels).buttons == 1);
    channels[8] = switch_input(360); CHECK(mapper.map(channels).buttons == 0);
    channels[8] = switch_input(710); CHECK(mapper.map(channels).buttons == 2);
    channels[8] = switch_input(670); CHECK(mapper.map(channels).buttons == 2);
    channels[8] = switch_input(640); CHECK(mapper.map(channels).buttons == 0);
    channels.fill(172); CHECK(mapper.map(channels).buttons == 0x5555);
    channels.fill(1811); CHECK(mapper.map(channels).buttons == 0xAAAA);
    mapper.reset(); channels = center(); CHECK(mapper.map(channels).buttons == 0);
}
void link_recovery() {
    InputState state;
    const auto values = center();
    CHECK(state.sample(0).state == LinkState::Waiting);
    state.accept(values, 0); CHECK(state.sample(0).state == LinkState::Recovering);
    state.accept(values, 1000); state.invalid_frame();
    state.accept(values, 2000); state.accept(values, 3000);
    CHECK(state.sample(3000).state == LinkState::Recovering);
    state.accept(values, 4000); CHECK(state.sample(4000).state == LinkState::Active);
    state.invalid_frame(); CHECK(state.sample(253999).state == LinkState::Active);
    CHECK(state.sample(254000).state == LinkState::Lost);
    const auto generation = state.sample(254000).generation;
    state.accept(values, 254000); CHECK(state.sample(254000).state == LinkState::Recovering);
    CHECK(state.sample(254000).generation != generation);
    state.accept(values, 255000); state.accept(values, 256000);
    CHECK(state.sample(256000).state == LinkState::Active);
    CHECK(state.sample(256000).ever_active);
    state.accept(values, 600000); state.accept(values, 850000);
    CHECK(state.sample(850000).state == LinkState::Recovering);
}
int64_t fake_now = 0;
int64_t clock_us() { return fake_now; }
struct Store final : BootStore {
    uint32_t count = 0;
    unsigned writes = 0;
    bool read_ok = true, write_ok = true;
    bool read(uint32_t& value) override { value = count; return read_ok; }
    bool write(uint32_t value) override { ++writes; if (!write_ok) return false; count = value; return true; }
};
void boot_counter() {
    Store store;
    for (unsigned cycle = 0; cycle < 2; ++cycle) {
        for (uint32_t expected : {1u,2u,3u,0u}) {
            BootSequence boot;
            CHECK(boot.begin(store, clock_us));
            CHECK(store.count == expected);
            CHECK(boot.recovery() == (expected == 3));
        }
    }
    store.count = 2; fake_now = 100;
    BootSequence boot; CHECK(boot.begin(store, clock_us));
    const auto writes = store.writes;
    boot.service(store, 2000099); CHECK(store.count == 3);
    boot.service(store, 2000100); CHECK(store.count == 0 && boot.recovery());
    boot.service(store, 9000000); CHECK(store.writes == writes + 1);
    BootSequence normal; CHECK(normal.begin(store, clock_us)); CHECK(!normal.recovery());
    store.count = 0xFFFFFFFF; BootSequence invalid;
    CHECK(!invalid.begin(store, clock_us)); CHECK(invalid.recovery() && invalid.fault());
    store.count = 0; store.read_ok = false; BootSequence failed_read;
    CHECK(!failed_read.begin(store, clock_us)); CHECK(failed_read.recovery());
    store.read_ok = true; store.write_ok = false; BootSequence failed_write;
    CHECK(!failed_write.begin(store, clock_us)); CHECK(failed_write.recovery());
    store.write_ok = true; BootSequence failed_clear; CHECK(failed_clear.begin(store, clock_us));
    store.write_ok = false; failed_clear.service(store, fake_now + 2000000);
    CHECK(failed_clear.clear_failed()); CHECK(!failed_clear.recovery());
}
void descriptor_and_bytes() {
    Controls controls{};
    controls.axes = {0,32768,65535,0x1234,0xABCD,1,2,3}; controls.buttons = 0x8001;
    const auto bytes = Mapper::serialize(controls);
    CHECK(bytes.size() == 18);
    CHECK(bytes[0] == 0 && bytes[2] == 0 && bytes[3] == 0x80);
    CHECK(bytes[4] == 0xFF && bytes[5] == 0xFF);
    CHECK(bytes[6] == 0x34 && bytes[7] == 0x12);
    CHECK(bytes[16] == 1 && bytes[17] == 0x80);
    unsigned size_bits = 0, count = 0, input_bits = 0, feature_bits = 0, report_id = 0, collections = 0;
    uint32_t logical_max = 0;
    bool saw_axis_max = false;
    std::vector<uint8_t> usages;
    const auto& descriptor = cfg::kReportDescriptor;
    for (std::size_t i = 0; i < descriptor.size();) {
        const auto tag = descriptor[i++];
        const unsigned length = (tag & 3) == 3 ? 4 : (tag & 3);
        CHECK(i + length <= descriptor.size());
        uint32_t value = 0;
        for (unsigned j = 0; j < length; ++j) value |= uint32_t(descriptor[i++]) << (j*8);
        switch (tag & 0xFC) {
            case 0x74: size_bits = value; break;
            case 0x94: count = value; break;
            case 0x84: report_id = value; break;
            case 0x24: logical_max = value; break;
            case 0x08: if (value >= 0x30 && value <= 0x37) usages.push_back(static_cast<uint8_t>(value)); break;
            case 0x80: input_bits += size_bits * count; if (size_bits == 16) { CHECK(logical_max == 65535); saw_axis_max = true; } break;
            case 0xB0: CHECK(report_id == cfg::kDiagnosticReportId); feature_bits += size_bits * count; break;
            case 0xA0: ++collections; break;
            case 0xC0: --collections; break;
            default: break;
        }
    }
    CHECK(input_bits == bytes.size()*8 && report_id == 1 && collections == 0 && saw_axis_max);
    CHECK(feature_bits == cfg::kDiagnosticPayloadSize * 8);
    CHECK(usages == std::vector<uint8_t>({0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37}));
    CHECK(cfg::kConfigurationDescriptor[2] == cfg::kConfigurationDescriptor.size());
    CHECK(cfg::kWireReportSize <= cfg::kEndpointSize);
}
void report_schedule() {
    ReportSchedule schedule;
    auto value = Mapper::serialize(Mapper::failsafe());
    CHECK(schedule.due(value,0,0,0)); schedule.sent(value,0,0);
    CHECK(!schedule.due(value,1000,0,0));
    value[0] = 1; CHECK(!schedule.due(value,999,0,0)); CHECK(schedule.due(value,1000,0,0));
    schedule.sent(value,1000,0);
    CHECK(!schedule.due(value,4999,1,0)); CHECK(schedule.due(value,5000,1,0));
    CHECK(schedule.due(value,2000,0,1)); // Mount/resume/failsafe forces a fresh report.
}
}
int main() {
    const std::pair<const char*, void(*)()> cases[]{
        {"CRSF vectors and chunk boundaries",parser_vectors}, {"CRSF corruption and resynchronization",parser_faults},
        {"CRSF deterministic fuzz",parser_fuzz}, {"Axis ranges and channel mapping",mapping_ranges},
        {"Switch hysteresis and buttons",switches}, {"Link timeout and recovery",link_recovery},
        {"NVS boot policy and write failures",boot_counter}, {"HID descriptor and serialization",descriptor_and_bytes},
        {"USB report scheduling",report_schedule}
    };
    unsigned failures = 0;
    for (const auto& test : cases) {
        try { test.second(); std::cout << "PASS " << test.first << '\n'; }
        catch (const std::exception& e) { ++failures; std::cerr << "FAIL " << test.first << ": " << e.what() << '\n'; }
    }
    return failures ? 1 : 0;
}
