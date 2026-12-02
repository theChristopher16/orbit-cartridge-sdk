# Apogee Run

Apogee Run is a two-lap spacecraft race at a test range near Saturn. The C engine projects the road, gates, boost pads, and opponents into a 160 × 144 framebuffer. The player ship uses the same mesh as the Blender model in this project.

## Drive

- D-pad left and right steer.
- A accelerates. Down brakes. Up spends boost.
- Cyan strips refill boost and give a speed kick. Amber barriers slow the ship.
- B ends the run and writes the best completed race time and position to the cartridge.

In the browser, Space or Z accelerates, the arrow keys steer, brake, and boost, and R restarts. The browser stores its record in local storage and has optional synthesized engine audio.

## Build and test

From this folder, build the 32 KiB cartridge and the self-contained browser preview.

```sh
make LCC=/path/to/gbdk/bin/lcc WASM_CC=clang WASM_LD=wasm-ld all check
make LCC=/path/to/gbdk/bin/lcc PYTHON=/path/to/pyboy-venv/bin/python check-cart
make art
```

Open the generated `index.html` in a browser. `craft.json` defines the editable geometry used by the C renderer and the Blender scene. `course.json` holds the course, spacecraft livery and wingspan, and default cartridge identity. To issue a distinct copy, build with a fresh `OUT` directory and an eight-byte hexadecimal `CARTRIDGE_ID`.

From the repository root, build the paired ESP32 application with the pinned ESP-IDF toolchain active.

```sh
scripts/build-mcu.sh --apogee
```

Use the matching [firmware build instructions](../../../docs/firmware.md) to prepare the Chromatic. The application profile includes both Apogee Run and Lumen Terrace. Both use Orbit’s existing FPGA mailbox. Apogee Run stages the race pack from the cartridge before launch and saves only completed race records. The cartridge launcher checks the record identity and checksum before writing the race journal at SRAM offsets `0x1f80` and `0x1fa0`. Lumen Terrace uses its own slots at `0x1fc0` and `0x1fe0`.
