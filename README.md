# Orbit Cartridge SDK

Build Game Boy Color cartridges that can call the ESP32 inside a ModRetro Chromatic running [Chromatic Orbit](https://github.com/theChristopher16/chromatic-orbit). A GBDK program opens the FPGA mailbox, discovers the firmware's capabilities, and sends commands. The cartridge can supply game data and store saves in its own SRAM.

| Example | What it does |
| --- | --- |
| [BLE Scan](examples/ble-scan) | Detects a compatible bridge, shows Wi-Fi status, and displays the result of a passive BLE scan. |
| [Orbit Launcher](examples/orbit-launcher) | Uploads a small scene descriptor and launches an ESP32-rendered demo. |
| [Apogee Run](experiments/native-cartridge/apogee-run) | A two-lap spacecraft race with a cartridge-owned track pack, craft identity, and best-time record. The engine and display driver run on the ESP32. |

## Build the cartridges

Install [GBDK-2020](https://github.com/gbdk-2020/gbdk-2020/releases), Make, a host C compiler, and Python 3. The demo ROMs were built with GBDK 4.6.0.

```sh
make roms LCC=/path/to/gbdk/bin/lcc
make check
```

Outputs are `build/ble-scan/orbit-ble-scan.gbc`, `build/orbit-launcher/chromatic-orbit-demo.gbc`, and `build/apogee-run/apogee-run.gbc`. See the [releases page](https://github.com/theChristopher16/orbit-cartridge-sdk/releases) for downloads.

With [PyBoy](https://github.com/Baekalfen/PyBoy) installed in the active Python environment, run `make check-roms LCC=/path/to/gbdk/bin/lcc` to verify the release ROM headers and the fallback screens. Use `make check-cart LCC=/path/to/gbdk/bin/lcc` to test the Apogee ROM against a simulated mailbox backed by the actual C game runtime. It checks upload, record write, reload, and rejection of a foreign cartridge identity.

For a playable browser build of the same race engine, run `make web` with Clang and `wasm-ld` on PATH, then open `build/apogee-run/index.html`.

## Use the SDK

- Add [orbit_mailbox.c](sdk/orbit_mailbox.c) and [orbit_mailbox.h](sdk/orbit_mailbox.h) to your GBDK project for discovery, Wi-Fi status, and asynchronous command handling.
- Use [orbit_link.c](sdk/orbit_link.c) and [orbit_link.h](sdk/orbit_link.h) for the original scene-launch protocol.
- Read the [mailbox ABI](docs/mailbox.md) for register semantics, capability bits, upload and save opcodes, and timeout handling. Each game should supply a fallback when its required capability is absent.
- See [firmware builds and hardware compatibility](docs/firmware.md) for the exact ESP32 and FPGA source pins and supported profiles.

Hardware-dependent commands require the Orbit mailbox on both the FPGA and ESP32. Stock hardware modes and ordinary emulators can exercise the cartridge UI and fallback. Apogee Run's browser build exercises the race engine without a handheld.

The Apogee release ROM was compared byte-for-byte with the physical cartridge test ROM. The physical race finished in 19.30 seconds, second place. Earlier physical firmware tests demonstrated a passive BLE scan with Wi-Fi connected. The BLE Scan example in this repo is a new cartridge front end for that interface.

## License

GPL-3.0-or-later for the SDK and original examples. See [COPYING](COPYING) and [NOTICE](NOTICE.md) for the ModRetro-based firmware, upstream source pins, and component notices.
