# Airstick implementation plan

Date: 2026-12-07. Status: firmware and automated host tests implemented; see Validation.md for current build/deployment evidence and outstanding physical acceptance tests. The milestones below remain the acceptance criteria.

## 1. Goal and agreed behavior

Build a USB receiver dongle that lets a Mode 2 ExpressLRS radio control PC RC/flight simulators. The RP2 V2 receives ELRS and outputs CRSF; the ESP32-S3 decodes it and presents one standard USB HID joystick.

The following decisions were confirmed with the project owner:

- Target RC/flight simulators using standard USB HID. Xbox/XInput emulation is outside the first release.
- Use AETR: CH1 roll, CH2 pitch, CH3 throttle, CH4 yaw.
- Match the web tester's Airstick Mode 2 layout: CH1–8 correspond to browser axes 0–7, with left stick on axes 3/2 and right stick on axes 0/1. The intended control experience is equivalent to connecting the radio directly by USB; verify that equivalence against the actual radio, not by copying its USB identity.
- Expose all 16 input channels: CH1–8 as eight analog axes; CH9–16 as switch buttons.
- Let the user assign radio mixes and application bindings. Firmware provides a stable channel-to-HID mapping without assigning simulator-specific actions.
- After a dropout, resume automatically when valid control data returns. No low-throttle rearm requirement.
- Support three-boot firmware recovery: persistently increment a Preferences/NVS counter at startup, clear it after two seconds, and skip HID for the entire boot if the incremented count reaches three.
- Count every application restart. Wrap the incremented count from 4 to 0 so the next restart after count 3 can return to HID without waiting for the timed clear.
- Use the TENSTAR ESP32-S3-Zero and its onboard RGB LED for status indication.

Mode 2 specifies stick functions, not the order of transmitted channels. The radio model must explicitly provide the agreed AETR channel order.

## 2. Scope and initial defaults

Implement a single USB joystick with eight 16-bit axis fields and at most sixteen buttons, not twenty-four. The default is sixteen buttons: each of CH9–16 supplies two buttons, one for low and one for high, with neither pressed at center. This retains three-position switch behavior while leaving all action bindings to the simulator.

Use ESP-IDF, C/C++, and Espressif's TinyUSB integration. Keep radio parsing and mapping independent of the ESP-IDF runtime so the same implementation can be tested on a host PC.

Integrate a compatible, pinned Arduino-ESP32 component to use its `Preferences` library for the boot counter. Retain explicit ESP-IDF application startup and USB ownership; Arduino integration must not automatically start a USB device stack before the recovery decision. Preferences is Arduino-ESP32's NVS-backed key/value API, not a standalone ESP-IDF library. [Espressif Preferences documentation](https://docs.espressif.com/projects/arduino-esp32/en/latest/libraries/preferences.html).

Use the latest stable SDK, excluding prereleases. As verified on 2026-12-07, pin **ESP-IDF v6.1.1** and **Arduino-ESP32 4.0.0**, whose release is based on ESP-IDF v6.1.1. Pin a compatible Espressif USB component during the initial build and record the resolved dependencies. Recheck stable releases when implementation begins; record any upgrade explicitly instead of using floating dependencies. Release metadata takes precedence over stale compatibility text in unversioned documentation. [ESP-IDF v6.1.1](https://github.com/espressif/esp-idf/releases/tag/v6.1.1), [Arduino-ESP32 4.0.0](https://github.com/espressif/arduino-esp32/releases/tag/4.0.0).

Proposed engineering defaults, to be verified during implementation:

| Setting | Initial value / policy |
| --- | --- |
| Board | TENSTAR ESP32-S3-Zero; confirm chip marking, flash capacity, and PSRAM on the physical board |
| Runtime memory | Internal RAM; PSRAM disabled initially |
| UART | UART1, 420000 baud, 8 data bits, no parity, 1 stop bit, non-inverted, no flow control |
| Receiver protocol | Standard CRSF, not inverted CRSF or SBUS |
| USB | Full-speed HID joystick; 1 ms interrupt-IN polling interval |
| Report cadence | At most one submission per 1 ms service interval; latest state wins |
| Link-loss timeout | 250 ms since last accepted RC channel frame |
| Recovery | Three consecutive valid RC channel frames, each separated by less than the timeout |
| Boot recovery | Each application startup advances 0 → 1 → 2 → 3 → 0; only count 3 selects firmware-update recovery |
| Boot counter reset | One successful write of zero two seconds after the startup increment, in both normal and recovery boots |
| Axis filtering | None; no firmware expo or default deadband |
| Switch thresholds | Low/high entry at 30%/70%; release at 35%/65% |
| Calibration | Fixed nominal endpoints initially, adjustable in build configuration |
| Runtime configuration | None in v1; radio and simulator supply user customization |

These timings are project choices rather than claims about ELRS latency. Record any adjustments made after measurement. Validate the selected SDK/component versions together in milestone 1 and preserve the dependency lock.

## 3. Channel and HID contract

### 3.1 Analog channels

| Radio channel | Mode 2 source / default role | Initial HID usage | Target browser axis | Failsafe value |
| --- | --- | --- | --- | --- |
| CH1 | Right stick horizontal / aileron, roll | X | 0 | 32768 |
| CH2 | Right stick vertical / elevator, pitch | Y | 1 | 32768 |
| CH3 | Left stick vertical / throttle | Z | 2 | 0 |
| CH4 | Left stick horizontal / rudder, yaw | Rx | 3 | 32768 |
| CH5 | Two-position switch by default | Ry | 4 | 32768 |
| CH6 | Three-position switch by default | Rz | 5 | 32768 |
| CH7 | Three-position switch by default | Slider | 6 | 32768 |
| CH8 | Two-position switch by default | Dial | 7 | 32768 |

CH5–8 remain continuous HID axes. The switch types above are defaults for the radio's Betaflight-style setup and web visualization, not firmware quantization or fixed application functions. Users may assign other controls in the radio and customize bindings in the target application. Neither an arm action nor a particular flight mode is hard-coded. On failsafe these auxiliary axes still use the neutral value above, even if it lies between a two-position switch's normal endpoints.

All HID axes use logical range 0–65535. Centered controls have midpoint 32768; throttle uses the complete range from minimum to maximum without center snapping. Sixteen-bit storage does not create additional resolution beyond the radio data.

Increasing radio channel values produce increasing HID values. Do not silently reverse pitch or any other channel. The user selects orientation in radio mixes or application calibration; verify stick directions during commissioning. In a centered setup, moving right increases roll/yaw, while vertical orientation is explicitly checked in the application.

The eight-axis choice follows the conventional Windows joystick representation, including six named axes and two sliders. Applications may display different axis names or orders, so document both channel number and HID usage. Validate both slider fields individually. [Microsoft DIJOYSTATE2 reference](https://learn.microsoft.com/en-us/previous-versions/windows/desktop/ee416628%28v%3Dvs.85%29).

The browser-axis column is an acceptance requirement for the tested host/browser combination. The HID usages are the initial descriptor design; verify and adjust that design if the host reorders fields. Do not change the agreed web preset to hide a firmware mapping mismatch. Compare direct USB radio input and the Airstick bridge using the same radio model, endpoints, and application calibration. Require equivalent control directions and assignments; a distinct Airstick device identity and separate first-time application binding are expected. Record differences in resolution or timing caused by ELRS instead of claiming byte-for-byte USB equivalence.

### 3.2 Switch channels

| Radio channel | Low button | High button | Center |
| --- | --- | --- | --- |
| CH9 | 1 | 2 | Neither |
| CH10 | 3 | 4 | Neither |
| CH11 | 5 | 6 | Neither |
| CH12 | 7 | 8 | Neither |
| CH13 | 9 | 10 | Neither |
| CH14 | 11 | 12 | Neither |
| CH15 | 13 | 14 | Neither |
| CH16 | 15 | 16 | Neither |

Use held button states, not generated clicks or toggles. A two-position switch selects low or high; a three-position switch adds a center/off state. For a momentary control that should release at rest, configure the radio channel to center at rest and high when pressed. Center-position actions and arbitrary multi-position encodings are outside the initial mapping.

Apply hysteresis independently per channel using normalized input `u` in [0, 1]: enter LOW at `u <= 0.30`, enter HIGH at `u >= 0.70`; leave LOW at `u >= 0.35` and HIGH at `u <= 0.65`. A direct low-to-high transition must work in one update. Never set both buttons from the same channel. On loss of input, clear all buttons regardless of the last switch positions.

### 3.3 Exact report format

Use one Generic Desktop / Joystick Application Collection, one Input report (ID 1), and absolute Data/Variable fields. The payload is 18 bytes; the report is 19 bytes on USB including its ID.

| Payload byte offset | Field | Radio source |
| --- | --- | --- |
| 0–1 | X, unsigned 16-bit little-endian | CH1 |
| 2–3 | Y | CH2 |
| 4–5 | Z | CH3 |
| 6–7 | Rx | CH4 |
| 8–9 | Ry | CH5 |
| 10–11 | Rz | CH6 |
| 12–13 | Slider | CH7 |
| 14–15 | Dial | CH8 |
| 16–17 | Buttons 1–16, bit 0 = Button 1 | CH9–16 |

Descriptor order and channel order are deliberately documented separately. Encode bytes explicitly instead of relying on compiler structure packing. Declare the axis maximum with a HID item encoding that represents positive 65535. Descriptor and serializer tests must agree on field widths, report ID, total length, and button bit order.

No hats, keyboard emulation, force feedback, or vendor driver are required. Keep the descriptor stable across radio configurations so application bindings survive updates. Handle applicable standard HID requests, including report retrieval and idle behavior, through the pinned stack. Reject unsupported report types cleanly.

### 3.4 Central HID configuration file

All HID-device configuration must live in one dedicated configuration file, separate from application startup, CRSF parsing, mapping algorithms, and USB runtime logic. Use `components/hid_config/include/hid_config.hpp` containing typed `inline constexpr` constants and immutable tables as the initial implementation. A declarative configuration file that generates equivalent constants is an acceptable alternative, provided it remains the single editable source of truth.

Centralize the following in that file:

- USB identity: authorized VID/PID, device version, manufacturer/product strings, and the stable serial-number generation policy.
- Normal device class is HID joystick from bring-up onward. Use `kProductName = "Airstick"` as the default configurable host-visible name; keep the name and all identity constants here. The HID class and product name do not replace the required numeric USB VID/PID fields.
- Device/interface configuration: HID usage page and application usage, interface and endpoint definitions, polling interval, power attributes, maximum advertised current, and any development-only HID+CDC profile selection.
- HID descriptors and report schema: report IDs, axis/button counts, usages, ordering, logical ranges, field widths, and flags. Define descriptor byte arrays here or generate them from the configuration tables.
- Input-to-HID mapping: source channel for each axis, axis calibration defaults, inversion/deadband defaults, switch-to-button assignments, switch thresholds/hysteresis, and startup/failsafe output values.
- HID report scheduling and behavior defaults, including maximum submission rate and supported report types.

The USB descriptor builder, report serializer, mapper, and related validation code must consume this shared configuration rather than maintain independent copies of device-specific numbers or mappings. Derive payload sizes, offsets, buffer capacities, and endpoint requirements from the schema where possible. Keep compile-time assertions for channel bounds, valid ranges, unique button assignments, and consistency between descriptor sizes and serialized reports.

Board pins, UART protocol settings, and the boot-recovery NVS counter remain in their respective modules; they are not HID-device configuration. Build-system options required by the USB stack must be derived from, or explicitly checked against, the selected HID configuration rather than become a second editable definition of the device. Per-device serial values may be generated at runtime using the centrally defined policy.

Changing a supported HID setting must require editing only this configuration file and rebuilding, without modifying parsing, mapping algorithms, or USB callbacks. Configuration remains compile-time in v1; no additional runtime settings UI or NVS configuration is implied. Changes to the report contract still require descriptor/serializer verification and updated user-facing channel documentation.

## 4. Radio and ELRS prerequisites

1. Create a dedicated Airstick model on the transmitter with Mode 2 and AETR mixes. Use straight-through stick mixes initially; avoid unwanted trim, expo, or flight-controller mixing during validation.
2. Assign CH5–8 to the desired analog controls or switches. Assign CH9–16 to controls suitable for the button mapping. A radio with fewer physical controls can still use logical switches and mixes.
3. Bind the RP2 V2 with compatible transmitter/receiver firmware and the appropriate regulatory domain. Record versions and receiver target; keep binding phrases private.
4. Select an ELRS mode that actually transports all 16 channels. Start evaluation with Full Resolution `16ch Rate/2` where supported by the installed firmware. Confirm all channels by changing each one individually at the receiver.
5. Record packet rate, switch mode, measured channel update rate, and any arming-mode interactions. CH5/AUX1 has special behavior in some ELRS modes; the firmware cannot turn a two-position over-the-air channel into a smooth analog axis.
6. Select CRSF receiver serial output and verify the UART baud rate with the actual RP2 firmware. Do not confuse transmitter-module serial settings with receiver-output settings.

The 16 fields in a CRSF message do not prove that every field is being refreshed over the radio. ELRS modes differ in channel availability, resolution, and update rate. Reject commissioning results where later channels are fixed placeholders. [ExpressLRS switch configuration](https://www.expresslrs.org/software/switch-config/) and [receiver serial protocols](https://www.expresslrs.org/software/serial-protocols/).

## 5. Hardware bring-up

The selected board is **TENSTAR ESP32-S3-Zero**. Confirm its physical revision and chip marking before wiring or selecting memory settings. A community board reference identifies an ESP32-S3-FH4R2 and a WS2812 LED on GPIO21, but this is not a manufacturer verification of the user's unit. Treat 4 MB flash / 2 MB PSRAM and GPIO21 as bring-up candidates until checked. The existing Waveshare PDF is comparative reference material, not a confirmed TENSTAR schematic. [TENSTAR community board reference](https://github.com/gin66/ESP32_projects/blob/master/boards/TENSTAR-ESP32-S3-Zero/README.md), [local reference library](Docs/Readme.md).

| Connection | Proposed implementation |
| --- | --- |
| RP2 5 V | ESP board USB-derived 5 V/VBUS, after power-budget verification |
| RP2 GND | ESP GND |
| RP2 TX | ESP GPIO4 as UART1 RX, provisional until physical board verification |
| RP2 RX | Unconnected in v1; reserve GPIO5 for possible future ESP UART TX |
| USB D− / D+ | Board-native GPIO19 / GPIO20; do not repurpose |

The initial bridge only listens to receiver output. It does not need to send telemetry or configure the receiver over CRSF. Verify reception with the receiver RX pad unconnected before finalizing the wiring guide.

Before connecting signal wires, verify RP2 UART levels are compatible with 3.3 V ESP GPIO. Measure USB current with the receiver active, verify the supply remains stable, and set the USB power descriptor truthfully. Do not backfeed a second supply into VBUS. Keep Wi-Fi and Bluetooth disabled in the bridge firmware.

For each hardware test, record the board revision, receiver revision, power source, and firmware versions. Preserve access to BOOT and RESET for recovery. Do not change eFuses as part of normal setup.

## 6. Firmware architecture

```mermaid
flowchart LR
    RP2[RP2 CRSF UART] --> UART[UART driver and receive task]
    UART --> Parser[Bounded CRSF parser]
    Parser --> State[Latest coherent 16-channel snapshot]
    State --> Link[Freshness and recovery state machine]
    Link --> Map[Axis and button mapping]
    Map --> HID[HID serializer and USB service]
    HID --> PC[PC simulator]
```

### 6.1 Module boundaries

| Module | Responsibility | Test seam |
| --- | --- | --- |
| `crsf` | Stream parsing, length/CRC validation, channel unpacking | Byte buffers in; validated frames out |
| `input_state` | Timestamped snapshots, counters, link state | Inject monotonic time and frames |
| `mapping` | Axis scaling, switch hysteresis, failsafe outputs | Channels plus state in; logical controls out |
| `usb_hid` | Descriptor, serialization, USB lifecycle | Inspect descriptor and exact report bytes |
| `hid_config` | Single source of constants/tables for HID identity, schema, mapping, and defaults | Compile-time validation and descriptor/schema consistency |
| `board` | UART setup, pins, onboard RGB status LED | Hardware integration |
| `main` | Startup, task creation, configuration, diagnostics | End-to-end operation |
| `boot_recovery` | Preferences counter, two-second clear, latched USB recovery decision | Inject storage results and monotonic time |

Use a UART receive task plus the USB stack's service mechanism and a small report scheduler. Publish a complete channel snapshot using a bounded overwrite queue or protected copy. Never expose a partly updated array. Attach the acceptance timestamp and sequence number to the same snapshot.

UART reception must continue while USB is disconnected, suspended, or busy. USB consumers take the most recent state; never drain a backlog of stale joystick reports. Avoid dynamic allocation and blocking logging in the steady-state input/report paths. Do not overcomplicate core affinity until measurements show a need.

### 6.2 CRSF parser

Implement standard packed RC channel frames first. In CRSF, type `0x16` carries sixteen 11-bit channels in 22 payload bytes. CRC8 uses polynomial `0xD5` over frame type and payload, excluding address and length. Bound complete frames to the protocol maximum of 64 bytes; the length field counts type, payload, and CRC. Pin the specification revision used. [TBS CRSF specification](https://github.com/tbs-fpv/tbs-crsf-spec/blob/main/crsf.md).

Implementation tasks:

- Accept arbitrary UART chunk boundaries, including one byte at a time and several frames per read.
- Validate address/sync against the pinned protocol and observed receiver traffic; do not assume one magic byte is sufficient framing validation.
- Check length before copying or indexing. For the supported channel frame, require enough payload for all sixteen values and handle any permitted extensions according to the pinned spec.
- Decode using unsigned shifts and masks, not compiler-dependent C bitfields.
- On invalid length or CRC, advance through buffered data to recover a valid frame without discarding an unnecessarily large UART block.
- Expire incomplete candidates after a bounded interval, provisionally 10 ms at the chosen baud rate. Verify this does not reject ordinary scheduling gaps.
- Skip valid unsupported frame types. They must not update the RC freshness timestamp.
- Count CRC errors, length errors, unknown types, UART overflow, accepted frames, and resynchronizations.
- On overflow, reset partial parsing state and recover. Fault injection must demonstrate bounded memory and recovery to later valid frames.

Support for other channel frame formats is deferred unless the actual RP2 emits them. Do not infer control freshness from link statistics or repeated bytes alone.

### 6.3 Axis normalization

Use build-configurable low, center, and high calibration values per analog channel. Start bench evaluation with nominal CRSF values 172 / 992 / 1811, then verify the actual radio output at -100%, center, and +100%. Extended limits and endpoint settings may differ.

For centered axes, clamp the input and map the lower half to 0–32768 and the upper half to 32768–65535 with exact center handling. For CH3 throttle, use one linear mapping across its calibrated minimum and maximum. Use sufficiently wide integer intermediates, defined rounding, and validation that `low < center < high`.

Do not automatically learn endpoints or center at startup: a displaced stick would corrupt calibration. CH5–8 use the same full-range transport without assumptions about their physical controls. Let the radio/app apply reversal, curves, deadband, and simulator calibration. The switch channels use fixed, documented normalization endpoints and hysteresis.

### 6.4 Link state and failsafe

| State | Entry condition | Output |
| --- | --- | --- |
| WAITING | Boot; no qualified RC stream yet | Failsafe report |
| RECOVERING | Valid frames arrive while waiting or after timeout | Failsafe until three-frame qualification completes |
| ACTIVE | Recovery qualification succeeds | Latest mapped channels |
| LOST | RC age reaches 250 ms | Failsafe report |

Only accepted RC channel frames refresh `last_valid_rc_us`. Reset qualification after a parser error affecting a candidate RC frame or an excessive inter-frame gap; unrelated valid telemetry does not count toward qualification. Use a monotonic clock and test timing boundaries explicitly.

While ACTIVE, hold the latest controls through short frame gaps below the timeout. At timeout, center every analog field except throttle, force throttle to zero, and release all buttons. Bypass ordinary switch hysteresis when creating this report. Reset switch state before processing recovery data.

Remain enumerated as a joystick during link loss. On recovery, resume current radio values after qualification, including current throttle; this is the user-approved simulator behavior. No arm switch or low-throttle gate is introduced.

Measure receiver behavior when RF disappears. A receiver that keeps sending indistinguishable held channel frames cannot be diagnosed as disconnected by a simple serial timeout. Verify that the selected receiver configuration stops valid RC output on RF loss; if it does not, investigate a reliable receiver-supported loss indication before accepting the release. Do not use unchanged stick values as a loss detector.

### 6.5 USB lifecycle and diagnostics

Implemented receiver troubleshooting uses read-only vendor Feature report ID 2 on the joystick interface; Input report ID 1 and its control mapping remain unchanged. Its 63-byte payload is centrally configured in `hid_config.hpp`: format version, RX GPIO, link state (one byte each); ten little-endian uint32 fields (UART bytes, accepted RC frames, CRC errors, length errors, partial timeouts, discarded bytes, other frames, overflows, UART errors, last-byte age in ms); a 16-byte recent UART sample; and uint32 uptime in ms. Age UINT32_MAX indicates no received bytes. Read with `tools/hid_inspect.py --diagnostics`. Feature writes have no effect. Counters wrap naturally at 32 bits and reset on application restart.

Keep USB state separate from radio state. Initialize failsafe values before enabling HID. When the host mounts or resumes, send the current safe or active snapshot; never replay a pre-disconnect report. Check endpoint readiness without blocking the receiver task.

The boot-recovery decision in section 6.6 takes precedence over all normal USB initialization. In a recovery boot, no HID descriptor is installed and no joystick is enumerated, regardless of receiver or host activity.

Use stable product/manufacturer strings, a stable device serial, and an authorized development VID/PID arrangement. Production VID/PID allocation remains a release decision; do not invent ownership of an identifier. Record descriptor changes and their implications for cached Windows bindings.

During normal bring-up and operation, enumerate as the HID joystick named by `hid_config.hpp`, including when no radio is connected. Count 3 selects the built-in programming interface instead. Initialization/storage failures also take the conservative non-HID fault path described below. The recovery interface uses the chip's own identity, not the configured HID name.

Use HID-only firmware for normal bring-up and release. If serial diagnostics later require a separate development build, keep HID present and use a composite HID+CDC configuration in the same USB device stack; this is not the default identity. Do not assume native USB Serial/JTAG remains simultaneously available: it shares the internal PHY with USB-OTG. Retain BOOT/RESET recovery. [Espressif USB device documentation](https://docs.espressif.com/projects/esp-usb/en/latest/esp32s3/usb_device.html).

Development diagnostics should expose raw CH1–16, mapped axes/buttons, RC age, accepted frame rate, parser errors, state transitions, and USB readiness. Rate-limit logs; log no binding credentials. Implement the onboard LED states in section 6.7 after verifying its pin, type, and color order.

Submit a fresh mapped report when input changes, at most once per 1 ms service interval; suppress unchanged reports unless the host's HID idle duration requests repetition. Queue only the latest state. Startup, failsafe, mount, and resume force a report on the next available service/poll opportunity. USB readiness must never block the receiver task. Honor suspend by stopping endpoint submissions and turning off the status LED. Resume with a fresh input/failsafe evaluation, not a cached pre-suspend report. Keep remote wake disabled initially. Measure suspended current with the RP2 powered: if the direct 5 V feed prevents meeting the applicable USB power requirements, resolve receiver power control before release rather than claiming compliance from the descriptor alone.

### 6.6 Three-boot firmware-update recovery

#### User-visible sequence

1. Power up the ESP32. Its saved boot count changes from 0 to 1.
2. Interrupt power after that write completes but before the two-second clear. Power up again; the count changes from 1 to 2.
3. Interrupt power again within the same window and power up a third time. The count reaches 3 and the ESP32 enters firmware-update recovery instead of starting HID.
4. Leave it powered and flash through the built-in USB Serial/JTAG interface. The counter clears after two seconds, but recovery stays latched until reset or power-off.
5. To exit recovery without flashing, restart once more. Before the timed clear, the stored count 3 increments to 4 and is immediately saved as 0, selecting HID. After the clear, the stored count 0 increments to 1, also selecting HID.

Alternatively, from a normally running device whose counter has already cleared to zero, press RESET three times, allowing each boot to write its count and pressing the next reset before its two-second clear. This produces counts 1, 2, and 3. Initial power-up also counts: if it has not yet cleared, only two additional resets are needed to reach 3. The counter is cyclic, not saturated; rapid continuing resets produce 0 → 1 → 2 → 3 → 0 repeatedly.

The two-second interval begins immediately after the successful increment write. This is an application-startup window, not a precise interval measured from the electrical power edge: ROM boot and NVS initialization happen first. A power interruption before the write completes may not count. Time spent powered off does not expire the sequence; only a powered boot that completes the clear resets it. Count every application startup, including reset-button, software-reset, watchdog, and brownout restarts; this also allows repeated startup failures to select recovery. ROM download mode does not execute this application counter logic.

#### Persistent storage and ordering

- Use a dedicated Preferences namespace `airstick_boot` and unsigned key `boot_count`, initially absent and therefore treated as zero. Keep the NVS partition in the normal firmware layout.
- Initialize NVS and the minimum library/runtime support needed for Preferences before starting TinyUSB, HID, receiver tasks, or other optional peripherals.
- Open the namespace read/write and read the count. Validate that the stored value is 0–3, then increment it; if the result is 4, replace it with 0 before synchronously persisting it. Do not clamp or saturate at 3. Check all storage results. A missing key is an initial state; an invalid stored value or read/type/storage error uses the storage-fault recovery path rather than silently becoming zero.
- Latch `recovery_this_boot = (count == 3)` in RAM before any HID initialization. Do not recalculate it when the saved count changes later.
- Schedule a one-shot clear for two seconds after the increment succeeds. Use a timer notification to a task for the flash write; do not write NVS from an ISR. Open Preferences, write zero, check the result, and close the handle. Run the same clear in recovery mode.
- On normal boots, start the bridge after the decision; do not introduce a blocking two-second delay into the normal input path. The counter clear is a startup-only flash operation: measure any transient scheduling impact and keep it out of UART/USB callbacks.
- On recovery boots, leave the bridge uninitialized and idle cooperatively while allowing the counter-clear task and hardware programming interface to operate. Do not restart automatically, sleep deeply, or allow a watchdog reset loop to interrupt flashing.

Conceptual flow, to be implemented with checked Preferences calls and an injectable storage adapter:

```text
initialize NVS / minimal Preferences support without starting USB-OTG
read previous boot_count (missing key means 0)
validate previous is in 0..3; otherwise enter storage-fault recovery
count = previous + 1
if count == 4:
    count = 0
persist count
latch recovery_this_boot = count == 3
schedule one checked write of boot_count = 0 after 2000 ms

if recovery_this_boot:
    preserve default USB Serial/JTAG and remain in recovery
else:
    initialize receiver, safe input state, and HID bridge

when clear deadline expires:
    persist boot_count = 0
    leave recovery_this_boot unchanged
```

Use exactly the increment and delayed clear writes during a successful boot; never write the counter on every loop or incoming frame. If opening, reading, or incrementing NVS fails, choose recovery without starting HID and report the failure where possible. If the delayed clear fails, retain the current boot mode and report that the next boot may still see the previous count. Do not erase the entire NVS partition as an automatic repair, and do not retry failed writes in a tight loop. Firmware-update instructions should normally preserve NVS.

#### Meaning of “factory-default state”

Here this means a programming-friendly startup state: no application HID or USB-OTG initialization, no reassignment of GPIO19/20, and the ESP32-S3's built-in USB Serial/JTAG controller available to the host. It does not mean erasing firmware, restoring a factory application partition, resetting settings, or modifying eFuses. Skipping HID alone does not put the CPU into the ROM downloader; the flashing tool must use the hardware controller's supported automatic download-mode entry. [Espressif USB Serial/JTAG console and programming behavior](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/usb-serial-jtag-console.html).

Verify with the pinned SDK/Arduino startup configuration that this interface actually enumerates and permits `idf.py -p COMx flash` without touching BOOT on the third startup. Prevent eager Arduino USB initialization and USB console settings from claiming the internal PHY for USB-OTG first. Retain manual BOOT/RESET download mode as fallback for firmware that never reaches the counter check, damaged NVS, or USB initialization faults. The three-boot path is accepted only after an actual successful firmware upload through it, not merely after observing that HID is absent.

### 6.7 Onboard RGB status LED

The LED is required for commissioning and normal operation. Implement a nonblocking state machine in the board module, using the verified addressable-LED driver (initial candidate: WS2812 on GPIO21). Set modest brightness, update only when color or blink phase changes, and never busy-wait in the UART or HID path. LED setup in recovery must not initialize USB-OTG or prevent flashing. A failed LED driver must not prevent the programming interface from remaining accessible.

| Condition | LED pattern | Meaning |
| --- | --- | --- |
| Fatal initialization/NVS error | Red, 100 ms on / 100 ms off | Bridge could not initialize; use programming recovery |
| Boot count 3 recovery | Purple, steady | HID disabled for this boot; ready for firmware update |
| USB not mounted | Blue, 500 ms on / 500 ms off | Normal HID startup selected; waiting for host connection |
| USB mounted, no qualified RC input yet | Amber, 500 ms on / 500 ms off | Waiting for valid radio channels |
| USB mounted, input ACTIVE | Green, steady | HID available with current radio input |
| USB mounted, input LOST or recovering after loss | Red, 500 ms on / 500 ms off | Failsafe output active; waiting for input recovery |
| USB suspended | Off | Host suspended the interface; suspend power policy applies |

Pattern priority is fatal error, count-3 recovery, USB-not-mounted, then the input-state indication. USB suspension overrides visual output to off while preserving the underlying state. Distinguish initial qualification from recovery after loss for the amber/red display. Before LED initialization it may be off; the recovery counter write must precede any optional LED delays. Document the same patterns in `Readme.md` and verify them using real radio/USB state changes.

## 7. Planned repository layout

```text
CMakeLists.txt
sdkconfig.defaults
partitions.csv           # single application plus NVS; verify size against TENSTAR flash
dependencies.lock
main/
  CMakeLists.txt
  idf_component.yml
  Kconfig.projbuild
  app_main.cpp
components/
  hid_config/
    include/hid_config.hpp  # all HID-device configuration constants and tables
  crsf/                 # portable parser and channel decoder
  input_state/          # snapshots and timeout/recovery logic
  mapping/              # portable scaling and switch conversion
  usb_hid/              # descriptor, report encoding, stack adapter
  board/                # pins and UART hardware setup
  boot_recovery/        # Preferences/NVS startup counter and USB recovery gate
tests/
  CMakeLists.txt         # host tests for the portable production code
  fixtures/             # independently verified CRSF packets
  hardware/             # repeatable manual procedures and results
tools/
  hid_inspect.py         # enumerate/read reports for commissioning
webtest/
  showjoystick.html      # existing browser monitor and default Airstick axis layout
Docs/
  Readme.md
  sources.json
  ... existing PDFs ...
Implementation.md
Readme.md
```

Add source files only as their milestones are implemented. Keep host tests on the real production logic rather than rewriting the algorithms in Python. A Python HID inspection utility is optional tooling, not part of the runtime data path; document its dependencies if added.

## 8. Ordered implementation milestones

### Milestone 1 — Reproducible build and board confirmation

1. Confirm hardware revision, memory size, pins, supply, and serial levels.
2. Use the latest stable ESP-IDF baseline specified in section 2, with the matching Arduino-ESP32 component for Preferences and a compatible USB component; commit version declarations and dependency lock. Verify that USB startup remains explicitly controlled by the application.
3. Add root and component CMake files, defaults, Kconfig options, and VS Code build/flash tasks that use the configured SDK rather than hard-coded local paths.
4. Build and flash a minimal application, then demonstrate BOOT/RESET recovery. This initial toolchain check is not the normal device identity; once HID bring-up starts, normal boots must enumerate as the configured HID joystick.
5. Implement the boot counter and nonblocking two-second clear before adding HID. Verify counts 1, 2, 3, and the fourth increment wrapping to 0, plus recovery remaining active after its timed clear.
6. Define an explicit single-application partition layout with NVS and no OTA requirement for v1. Verify it fits the actual flash capacity and preserve NVS during routine updates. Set and document initial UART buffer capacity, task stack sizes/priorities, and USB service ownership; measure overflow and stack high-water marks before finalizing these budgets.
7. Verify the TENSTAR LED pin/type/color order and implement the documented state patterns without blocking input processing.

Exit: clean build from documented setup, verified board boot, and a recorded SDK/component matrix. No joystick-functionality claim yet.

### Milestone 2 — HID compatibility prototype

1. Add the central `hid_config.hpp` file and implement the fixed descriptor and serializer from its constants/tables before integrating the radio. Verify there are no duplicate device-specific settings in USB callbacks, mapping code, or application startup.
2. In an explicitly marked development-only mode, generate distinct axis/button patterns so each field can be identified.
3. Verify one joystick, eight separately addressable axes, and sixteen buttons on Windows.
4. Validate both sliders and button mappings in at least one named target simulator. Remove or disable synthetic input in normal builds.
5. Verify the recovery gate runs before all HID startup paths. Enter recovery by three short boots and flash new firmware through USB Serial/JTAG without pressing BOOT; after the counter clear and reset, verify normal HID operation resumes.
6. Verify an additional reset before the recovery counter clear wraps 3 to 0 and immediately selects normal HID startup. Check the host-visible product name comes from `hid_config.hpp`.

Exit: no missing/aliased fields and repeatable USB enumeration. Resolve descriptor compatibility now, before building around an unverified report layout.

### Milestone 3 — CRSF receive and decoder

1. Implement the portable parser and golden-vector tests.
2. Add UART1 receive integration and counters.
3. Capture real receiver traffic; verify baud, addresses, frame types, endpoint values, and all sixteen channel changes.
4. Record the tested radio model and ELRS transport configuration.

Exit: valid channels recovered from realistic streams; malformed data never publishes controls; recovery works after corruption and overflow.

### Milestone 4 — Mapping and loss handling

1. Implement scaling, the sequential CH1–8 axis mapping, and CH9–16 button hysteresis. Keep CH5–8 continuous despite their default switch visualization.
2. Implement timed states and safe startup/loss reports.
3. Connect latest-state publication to HID without report queues that accumulate latency.
4. Verify automatic recovery and actual RF-loss behavior, including receiver power loss and TX-off cases.

Exit: all channel-to-HID tests pass, startup is safe, and loss/recovery behaves exactly as documented.

### Milestone 5 — Performance and simulator validation

1. Measure receiver frame interval, mapping/queue delay, USB submission delay, and observed host update interval separately.
2. Check operation at the selected 16-channel ELRS mode and record its effective per-channel rate.
3. Test USB hubs, disconnect/reconnect, suspend/resume, and device resets.
4. Run a one-hour stationary/moving-input soak and at least twenty USB reconnect cycles, recording resets, UART overflows, and stuck controls.
5. Use `webtest/showjoystick.html` to compare the directly USB-connected radio against the wireless bridge. Verify left axes 3/2, right axes 0/1, auxiliary axes 4–7, and all sixteen firmware button assignments. Record the actual browser/OS and radio USB mode. The monitor can display other controllers with more buttons; that does not expand Airstick firmware beyond sixteen buttons.

Exit: no unexplained resets, growing queues, or stuck controls. Target p99 below 5 ms from complete valid UART frame acceptance to successful HID submission when the host is active and polling normally. This is a bridge-processing target, not a guaranteed RF-to-simulator latency. Investigate and record missed targets rather than claiming an unmeasured result.

### Milestone 6 — Installation and release package

1. Replace planned README commands with tested build/flash/recovery instructions.
2. Document final wiring, the complete channel map, ELRS settings, and simulator bindings/calibration.
3. Provide firmware artifacts, checksums, exact tool versions, partition/flash offsets from the build, and release notes. Do not guess offsets or erase user data unnecessarily.
4. Document known compatibility limits, tested applications, identity allocation, and remaining hardware variants.
5. Include the three-boot recovery procedure, the two-second on-time window, fourth-startup wrap to 0, recovery COM-port selection, and manual BOOT/RESET fallback. Explain that recovery remains active until reset even after the counter clears. Include the status LED table in the README.

Exit: another developer can build and install using the documented steps, and a user can verify all sixteen input channels without reading source code.

## 9. Verification matrix

| Area | Required cases | Expected result |
| --- | --- | --- |
| Parser | Independent valid frame vectors; all channel bit boundaries | Exact sixteen decoded values |
| Stream handling | Every possible split point; concatenated frames; noise | Same decoded sequence, bounded storage |
| Invalid input | Bad CRC, impossible length, truncation, unsupported types, overflow | No invalid publication; later valid frame recovered |
| Scaling | Minimum, center, maximum, out-of-range values, asymmetric calibration | Exact endpoints/center, monotonic clamped output |
| Axis mapping | Change CH1–8 one at a time | Only the specified HID axis changes |
| Switches | Low/center/high, direct low-to-high, threshold jitter | Correct pair, hysteresis, never both buttons |
| Report bytes | Axis extremes, button bits 1 and 16, ID and length | Matches descriptor byte-for-byte |
| HID configuration | Review all device settings; build a supported configuration variation; invalid schema checks | One editable configuration source; descriptor, mapping, and serializer agree; invalid constants fail validation |
| Startup/loss | No receiver, TX off, receiver unpowered, UART disconnected | Safe output; timeout based only on valid RC frames |
| Recovery | One/two/three good frames, intervening error/gap | Resume only after qualification; no throttle gate |
| USB lifecycle | Boot, busy endpoint, unplug, suspend, resume | No blocked UART task or stale report playback |
| Boot counter | Missing key; interrupted boots 1/2/3/4; stored count outside 0–3; normal boot exceeding two seconds | Counts 1/2/3/0; only 3 selects recovery; fourth startup enables HID; invalid stored values take fault recovery |
| Boot recovery latch | Third boot kept powered beyond two seconds; receiver data and host reconnect during recovery | Counter becomes zero while HID remains absent for the entire boot |
| Firmware upload | Three-boot entry, USB Serial/JTAG enumeration, actual flash without BOOT, reset after successful clear | Flash succeeds; subsequent normal boot restores HID |
| Counter robustness | Power loss around either write; failed read/write; reset/brownout loops; long power-off interval | No false guarantee of a completed write; conservative recovery on startup storage failure; no automatic NVS erase |
| ELRS transport | Individually exercise CH1–16 | Actual receiver values change as expected |
| Application | Named simulator calibration and live bindings | All needed axes/buttons usable, directions confirmed |
| Direct USB equivalence | Same radio model directly over USB and via ELRS bridge in web tester | Agreed axis indices/directions and usable buttons; differences in host identity, resolution, or timing recorded |
| Status LED | Waiting, active, lost, recovery, fault, USB not mounted and suspend | README patterns match; LED updates do not block input or flashing |

Run host tests with CTest through the chosen compiler; use sanitizers where the host toolchain supports them. Add automated clean-build and host-test checks once those targets exist. Keep hardware results separate from automated results.

The timeout acceptance bound is 250 ms from the last accepted RC frame plus one report service interval and the next available host poll. Transmitter-off detection additionally includes whatever delay the receiver introduces before stopping RC frames; measure it separately. USB disconnect removes the host device, so firmware cannot deliver a final safe report through an unplugged cable.

## 10. Remaining commissioning information

The behavioral choices needed to draft this plan are settled. The following facts are still needed before implementation can be called hardware-validated:

- Physical TENSTAR ESP32-S3-Zero revision, verified memory capacity, LED type/pin, and available UART pins.
- Actual transmitter, RP2, EdgeTX, and ELRS versions, plus the selected 16-channel radio mode.
- Names and versions of the first simulator applications to certify. Until named, Windows enumeration and raw HID inspection are only baseline checks.
- Verified receiver signal levels, USB power budget, and receiver behavior on RF loss.
- Numeric VID/PID allocation and stable serial policy; normal HID class and the configurable product name are already settled.

These are milestone verification items, not claims that testing has already happened. Changes to the agreed HID channel contract should be discussed before implementation because they affect saved application bindings.

