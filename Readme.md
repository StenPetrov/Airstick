# Airstick

Airstick turns an ExpressLRS radio, such as a RadioMaster Pocket ELRS, into a wireless PC joystick. A RadioMaster RP2 V2 receives the radio link and sends CRSF channel data over UART to an ESP32-S3 Zero. The ESP32 presents a USB HID joystick to the PC.

```text
Pocket / 2.4 GHz ELRS transmitter
             | wireless ELRS
         RP2 V2 receiver
             | CRSF UART
         ESP32-S3 Zero
             | USB data + power
         PC / simulator
```

## Status

Firmware and host tests are implemented. The portable parser, mapping, failsafe, recovery counter, report descriptor, and report scheduler pass automated tests. See `Validation.md` for build, deployment, and physical verification results.

See [Implementation.md](Implementation.md) for the detailed plan: Mode 2/AETR input, CH1–8 as joystick axes, CH9–16 as switch buttons, firmware architecture, milestones, and validation criteria.

The selected board is the **TENSTAR ESP32-S3-Zero**. Verify its physical revision, memory capacity, and LED pin before configuring the build. Development uses C/C++, ESP-IDF, the Espressif USB device stack (TinyUSB), and Arduino-ESP32's Preferences library for the NVS boot counter. The Waveshare schematic in `Docs/` is comparative reference material, not a verified TENSTAR schematic.

## Open in VS Code

Open `Airstick.code-workspace`, or run:

```powershell
code Airstick.code-workspace
```

Install the workspace recommendations (Espressif ESP-IDF and Microsoft C/C++). Follow the [ESP-IDF VS Code setup guide](https://docs.espressif.com/projects/vscode-esp-idf-extension/en/latest/installation.html) to configure the SDK and tools. Use the latest stable SDK: the baseline verified on 2026-12-07 is [ESP-IDF v6.1.1](https://github.com/espressif/esp-idf/releases/tag/v6.1.1) with [Arduino-ESP32 4.0.0](https://github.com/espressif/arduino-esp32/releases/tag/4.0.0), based on that SDK. The SDK and managed components are pinned; keep `dependencies.lock` with the source. Record and validate any version update. Keep machine-specific SDK paths and COM ports in user settings.

## Hardware and assembly

- TENSTAR ESP32-S3-Zero.
- RadioMaster RP2 V2 2.4 GHz ELRS receiver.
- RadioMaster Pocket ELRS or another compatible 2.4 GHz ELRS transmitter. A Pocket CC2500 needs a compatible external ELRS module.
- USB data cable, insulated wire, and an enclosure or insulated mounting surface.

The initial wiring is RP2 **TX → GPIO4**, **GND → GND**, and **5V → USB-derived 5V** on the ESP32 board. Receiver RX is unconnected; this firmware only receives CRSF. GPIO19/20 remain reserved for USB. Check pin labels and receiver signal levels before wiring: GPIO uses 3.3 V logic and is not 5 V tolerant. Disconnect power while wiring and avoid a second supply backfeeding USB. Measure the combined board/receiver load; the prototype USB descriptor requests 250 mA.

The connected board reports 4 MB flash and 2 MB PSRAM. PSRAM is disabled. GPIO21/WS2812 GRB is the onboard LED configuration; physical LED and receiver wiring verification remain commissioning items. Hardware settings live in `components/board/include/board_config.hpp`.

## Build and automated tests

Install Git and Python, then open a PowerShell terminal at the project root:

```powershell
./tools/setup.ps1
./tools/idf.ps1 build
./tools/test.ps1
```

Setup installs ESP-IDF v6.1.1 under `.cache/esp-idf` and tools under `.cache/espressif`. Downloads require internet access. The build resolves the pinned Arduino-ESP32 4.0.0, esp_tinyusb 3.0.1, and led_strip 3.1.1 components. Existing compatible installations can be used through `IDF_PATH` and `IDF_TOOLS_PATH`. Host tests need CMake and a C++ compiler; the script also discovers Visual Studio C++ Build Tools. VS Code tasks provide build, tests, flash, and the web server.

Generated `sdkconfig` overrides `sdkconfig.defaults`; use `menuconfig` for an existing build or move `sdkconfig` aside when intentionally regenerating defaults. The build targets ESP32-S3 with 4 MB flash and a single factory application partition. A component-specific CMake workaround keeps an upstream IDF HAL aggregate-initialization warning nonfatal in Arduino; application warnings retain their normal treatment.

## Install and connect

Firmware has been flashed successfully. Windows enumerates **Airstick**, and live radio input is confirmed through raw HID reports. The deployed descriptor uses eight distinct axis usages, including Slider for CH7 and Dial for CH8; this fixes the original Chrome seven-axis collision. Full browser and simulator acceptance remains in [Validation.md](Validation.md). To collect the binaries with checksums and build-derived flash offsets, run `python tools/package.py`; output goes to ignored `dist/`.

1. Connect the ESP32 directly to the PC with a USB data cable.
2. Select its actual serial port in VS Code. If needed, hold BOOT, press/release RESET, then release BOOT to enter download mode.
3. In the ESP-IDF terminal run `./tools/idf.ps1 -p COMx flash`, replacing `COMx` with the actual port. Reset afterward. A running USB HID application may change or remove the serial port; use BOOT/RESET to recover flashing access.
4. Configure the RP2 for CRSF serial output. Bind it to the transmitter using compatible ELRS firmware major versions and the matching regulatory domain. See the [ExpressLRS binding guide](https://www.expresslrs.org/quick-start/binding/). Do not commit binding phrases.
5. The firmware enumerates as a standard USB HID joystick using the PC's built-in HID driver. Open Windows `joy.cpl`, verify the controls, then select and calibrate the joystick in the simulator. XInput-only games may need separate compatibility software.

## Default controls and device identity

Normal boots expose one standard HID joystick, named **Airstick** by default. Its product name, USB identity fields, descriptors, and channel mappings are configured in `components/hid_config/include/hid_config.hpp` . Firmware-update recovery uses the chip's built-in programming interface instead.

| Radio channel | Browser axis / buttons | Default control |
| --- | --- | --- |
| CH1 | Axis 0 | Right stick horizontal / roll |
| CH2 | Axis 1 | Right stick vertical / pitch |
| CH3 | Axis 2 | Left stick vertical / throttle |
| CH4 | Axis 3 | Left stick horizontal / yaw |
| CH5 | Axis 4 | Two-position switch |
| CH6 | Axis 5 | Three-position switch |
| CH7 | Axis 6 | Three-position switch |
| CH8 | Axis 7 | Two-position switch |
| CH9–16 | Button pairs 1/2 through 15/16 | Low/high; neither pressed at center |

CH5–8 remain continuous axes; their switch types are defaults for the radio/web tester. Customize radio mixes and application bindings as needed. Airstick supports up to sixteen buttons. Verify the target browser axis order on hardware and compare against the radio directly connected over USB; a separate device identity may require binding the controls once in the application.

## Firmware-update recovery

Every application startup, including RESET, software, watchdog, and brownout resets, advances a persistent Preferences/NVS counter through **0 → 1 → 2 → 3 → 0**. Each boot schedules a reset of the stored count to zero after two seconds. Only count **3** disables HID and leaves USB Serial/JTAG available for firmware updates. Clearing the stored count does not leave recovery during that boot.

From a normally running device that has completed its two-second clear, press RESET three times. Allow each startup to write the counter, then reset again before its two-second clear. The purple LED indicates recovery. Initial power-up also counts, so immediately after power-up only two further resets are needed. Select the programming COM port and flash the firmware.

To leave recovery, press RESET once more: if the saved count is still 3, the next increment reaches 4 and wraps to 0, starting HID. If the timed clear already occurred, the next count is 1, also starting HID. A very short reset before the counter write completes may not register. Time spent powered off does not clear the sequence. Manual BOOT/RESET download mode remains the fallback if application startup or NVS fails.

## Status LED

The firmware drives these RGB LED states. Verify its type and pin on the TENSTAR board before use; GPIO21/WS2812 is the initial candidate.

| LED | Meaning |
| --- | --- |
| Blue, blinking every 500 ms | Normal startup; USB host has not mounted the HID device |
| Amber, blinking every 500 ms | USB connected; waiting for the first qualified radio input |
| Green, steady | USB connected and radio input active |
| Red, blinking every 500 ms | Radio link lost or recovering; failsafe controls are being sent |
| Purple, steady | Firmware-update recovery; HID is disabled until restart |
| Red, rapid 100 ms on / 100 ms off | Initialization or NVS error; use programming recovery |
| Off during USB suspend | Host suspended the interface; indication resumes when the host resumes |

For the 500 ms patterns, the LED is on for 500 ms and off for 500 ms. Fault indication takes priority over recovery, then USB connection, then radio status; USB suspension turns the LED off. An unpowered board or a board that has not initialized its LED is also dark. Patterns and recovery flashing remain to be verified on hardware.

## Test and acceptance checklist

If the ESP32 flashes amber/yellow and the axes stay at startup failsafe, check that the RP2 has a live radio link, its serial output uses CRSF, and its **TX** pad connects to **GPIO4** with shared ground. GPIO4 is the pad number, not the fourth physical pin. Receiver RX is not the input source. A solid green ESP32 LED indicates qualified channel input.

The diagnostic firmware supports `python tools/hid_inspect.py --diagnostics` (requires `hidapi`). This reads a vendor feature report on the existing HID interface; it adds no joystick axes/buttons or serial port. Compare two readings: `uart_bytes` staying at zero points to no received UART data; increasing bytes with CRC/length errors points to malformed or incompatible serial traffic. `rc_frames` counts accepted channel frames. Link states are 0 waiting, 1 qualifying, 2 active, and 3 lost. A last-byte age of 4294967295 means no bytes received. The raw-byte sample is for diagnosis, not a complete frame capture.

For a live browser view, run `python -m http.server 8000 --bind 127.0.0.1 --directory webtest` from the project folder, then open [the controller monitor](http://localhost:8000/showjoystick.html). Focus the page and move a stick or press a controller button. [webtest/showjoystick.html](webtest/showjoystick.html) shows every browser-exposed controller, with selectable stick axes, raw axis bars, manual switch reference marks, and button/trigger indicators. The Gamepad API cannot expose arbitrary HID devices or infer switch types. Select the Airstick Mode 2 plot preset and verify the actual browser axis order against each physical control.

Automated tests cover CRC, split/corrupt/truncated streams, resynchronization and noise, channel scaling and isolation, button hysteresis, timeout and reconnect boundaries, NVS counter cycling/failures, descriptor layout, and USB scheduling. They do not replace physical acceptance tests:

- Compare the directly USB-connected radio and Airstick in the web tester; exercise all sixteen channels and calibrate the simulator.
- Check TX off, receiver power loss, and disconnected UART: after 250 ms without accepted RC data, centered axes return to neutral, throttle to minimum, and buttons release. Receiver RF-loss delay is additional. Three valid frames restore controls automatically.
- Verify triple-reset recovery, fourth-reset HID return, LED patterns, USB suspend/reconnect, and a one-hour soak. Measure latency and power use.

For raw Windows HID inspection, install `hidapi` in your Python environment and run `python tools/hid_inspect.py`. It reads report ID 1 (eight unsigned 16-bit axes and sixteen button bits, 19 bytes including ID). The local prototype uses VID:PID **CAFE:4004**, an example identity, not an allocated production VID/PID. Replace it before distribution. The serial is `AS-` plus the chip MAC. Normal operation is HID-only, so its programming COM port disappears until recovery/download mode.

## Project layout

- `components/` and `main/`: firmware, central HID configuration, and hardware drivers.
- `tests/` and `tools/`: host verification, setup, build, and HID inspection.
- `webtest/`: browser controller monitor.
- `AGENTS.md`: instructions for future development agents.
- `.vscode/` and `Airstick.code-workspace`: editor configuration.
- `Docs/`: manufacturer PDFs, USB specifications, source links, and checksums.

Start with [Docs/Readme.md](Docs/Readme.md) for source documentation. Third-party PDFs remain under their publishers' terms.
