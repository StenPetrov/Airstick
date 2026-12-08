# Reference library

Original publisher PDFs downloaded on 2026-12-07. Files are retained unchanged; copyright and terms remain with the publishers. Exact download URLs, byte counts, retrieval dates, and SHA-256 checksums are in [sources.json](sources.json).

| Local PDF | Publisher | Purpose |
| --- | --- | --- |
| [ESP32-S3 Zero schematic](ESP32-S3-Zero-Schematic.pdf) | Waveshare | Board wiring, USB connection, regulator, and pin conflicts |
| [ESP32-S3 datasheet](ESP32-S3-Datasheet.pdf) | Espressif | Chip capabilities, electrical limits, and pin functions |
| [ESP32-S3 technical reference manual](ESP32-S3-Technical-Reference-Manual.pdf) | Espressif | UART, USB, GPIO, and peripheral details |
| [RP2 receiver manual](RadioMaster-RP2-User-Manual.pdf) | RadioMaster | Receiver connections, setup, and binding |
| [Pocket manual](RadioMaster-Pocket-User-Manual.pdf) | RadioMaster | Example transmitter setup and controls |
| [USB HID specification 1.11](USB-HID-1.11.pdf) | USB-IF | HID interfaces, descriptors, and report behavior |
| [USB HID Usage Tables 1.7](USB-HID-Usage-Tables-1.7.pdf) | USB-IF | Joystick, axes, and button usage definitions |

The RP2 manual is the document linked from RadioMaster's RP2 V2 product page; its title says RP2 rather than V2. Confirm pad labels on the actual receiver. The project uses a **TENSTAR ESP32-S3-Zero**. The Waveshare schematic applies to a different manufacturer's board and is retained only as comparative reference material; verify TENSTAR wiring, memory, and LED details on the actual unit.

## Online references

- [TENSTAR ESP32-S3-Zero community reference](https://github.com/gin66/ESP32_projects/blob/master/boards/TENSTAR-ESP32-S3-Zero/README.md): a useful starting point, not a manufacturer-verified schematic for this unit.
- [ESP-IDF v6.1.1 release](https://github.com/espressif/esp-idf/releases/tag/v6.1.1) and [Arduino-ESP32 4.0.0 release](https://github.com/espressif/arduino-esp32/releases/tag/4.0.0): stable SDK baseline verified on 2026-12-07.

- [Waveshare ESP32-S3-Zero overview](https://docs.waveshare.com/ESP32-S3-Zero) and [resources](https://docs.waveshare.com/ESP32-S3-Zero/Resources-And-Documents).
- [RadioMaster RP2 V2 product page](https://radiomasterrc.com/products/rp2-expresslrs-2-4ghz-nano-receiver) and [manual index](https://radiomasterrc.com/pages/user-manuals).
- [ESP-IDF getting started](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/index.html) and [VS Code setup](https://docs.espressif.com/projects/vscode-esp-idf-extension/en/latest/installation.html).
- [Espressif USB device stack](https://docs.espressif.com/projects/esp-usb/en/latest/esp32s3/usb_device.html).
- [ExpressLRS documentation](https://www.expresslrs.org/) and [binding guide](https://www.expresslrs.org/quick-start/binding/).
- [CRSF protocol reference](https://github.com/tbs-fpv/tbs-crsf-spec): consult the specification when implementing framing, CRC, and packed channels; record the revision used by the implementation.
- [USB-IF HID specification index](https://www.usb.org/hid).

The software and protocol references above are maintained as web pages/repositories, not presented here as manufacturer-issued PDFs. Pin the relevant revisions when implementation starts.

## Refreshing references

Download replacement PDFs from the publisher, confirm they open and match the intended hardware, then update `sources.json`. On Windows, `Get-FileHash Docs\*.pdf -Algorithm SHA256` verifies local checksums. Do not assume a newer datasheet changes the capabilities of an older physical board.
