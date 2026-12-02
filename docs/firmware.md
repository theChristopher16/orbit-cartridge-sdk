# Firmware and hardware compatibility

The two firmware components are paired. The FPGA handles Game Boy execution and UART mailbox transport. The ESP32 presents the capabilities and handles BLE and native games. Use the capabilities returned by the running console as the cartridge's compatibility check.

## Build the ESP32 application

Install and activate [ESP-IDF v5.3.4 at commit `1b459d9`](https://github.com/espressif/esp-idf/tree/1b459d9c4950395dec12ce19256c73f9a41e306f) with the ESP32 toolchain. The script prepares a clean checkout at the pinned [ModRetro v4.6 commit](https://github.com/ModRetro/oss-chromatic-console-mcu/tree/63ed3b62b16768ad2415c9e3b865b438ca40fcc6).

| MCU command | Enables |
| --- | --- |
| `./scripts/build-mcu.sh --persistent-wifi` | SDK discovery, Wi-Fi status, USB Wi-Fi provisioning, passive BLE |
| `./scripts/build-mcu.sh --persistent-wifi --cart-demo` | Radio functions and ESP32 scene launcher |
| `./scripts/build-mcu.sh --apogee` | Scene launcher, Lumen Terrace, Apogee Run, and pack prefetch |

Add `--prepare-only` to validate the source checkout and patches without compiling. The script prints the source or image directory and writes SHA-256 checksums for built images. Default Wi-Fi credentials are blank. Follow the [local provisioning guide](../firmware/mcu/WIFI.md) to add a profile using your handheld's USB serial console.

## Build the FPGA

Install licensed Gowin FPGA Designer with `gw_sh` available, then run `./scripts/build-fpga.sh`. Add `--prepare-only` to verify the patches without running the vendor compiler. The script pins [ModRetro FPGA v18.14](https://github.com/ModRetro/oss-chromatic-console-fpga/tree/a01aa375147943cbcd4a41f41585220d55e0c28a) and the [Gameboy MiSTer core](https://github.com/MiSTer-devel/Gameboy_MiSTer/tree/44f43d5797cf6e67480c156b47974d6f1ca9ce4a).

The build checks the output part and device revision, GW5A-EV25UG256CC1/I0 revision A, and requires zero setup and hold violations. Use a board-specific firmware installation procedure. Identify the exact board and current flash layout, and back up the original firmware and cartridge data before installing an experimental build. A compiled image alone does not establish compatibility with every Chromatic revision.

## Use a test cartridge

Program the ROM onto a compatible rewritable cartridge with your cartridge reader, then verify it by reading it back. Apogee needs an MBC5-compatible cartridge with 8 KiB battery-backed or equivalent persistent SRAM. The BLE scanner and scene launcher do not use SRAM. A regular Game Boy cartridge goes through the existing Game Boy path. With the handheld powered off, swap the demo cart and any original game cart as you normally would.
