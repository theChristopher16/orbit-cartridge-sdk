# Cartridge mailbox ABI 1

All addresses below are in the Game Boy CPU's address space. Probe only in GBC mode. Write `C7` then `39` to `FF60` and check that it reads `C3`. The signature confirms the FPGA register interface. Query the version and capabilities to check that a live ESP32 endpoint supports your feature.

| Register | Use |
| --- | --- |
| `FF60` | Unlock and signature |
| `FF61` | Write a command, or write zero to clear a pending request |
| `FF62` | Live flags. Bit 0 Wi-Fi associated, bit 2 profile configured, bit 3 BLE ready. Bit 1 belongs to the original Chromatic Home integration. |
| `FF63` | Last reply, cleared when a new command is accepted |
| `FF64` | Reserved for the original Chromatic Home integration |
| `FF65` | 1 while a command is pending, 0 when idle |

Only one command can be pending. Wait for idle, write the command, and confirm that `FF65` becomes 1. A refused write can leave an older reply in `FF63`. Read the new reply only after the pending command clears. The SDK ticks once per VBlank and enforces a caller-supplied timeout. Poll Wi-Fi flags while awaiting a BLE result. Clearing a request abandons the reply at the mailbox and does not necessarily stop work already in progress on the ESP32.

The FPGA sends a UART request as `sequence, command` on channel `0A` and receives a status snapshot as `sequence, reply, flags, states` on channel `0F`. The `request_taken` pulse latches the request at UART packet acceptance. New commands can be sent immediately, with periodic packets to keep the lease alive and retry delivery. The FPGA accepts the reply only if the sequence matches the pending command and the reply is nonzero.

## Commands and replies

| Command | Meaning | Reply |
| --- | --- | --- |
| `02` | Start a passive BLE scan | `80 + count` on success, 0–127. Scan failure returns `03`. |
| `03` | Read the API version | `40 OR version`, currently `41` |
| `04` | Read capabilities | `40 OR mask`, see below |

Common replies are `01` for OK, `02` for denied, and `03` for failed. Interpret a reply in context of the command. For example, `80` is a successful zero-count scan.

| Capability mask | Meaning |
| --- | --- |
| `01` | Wi-Fi status |
| `02` | Passive BLE scan |
| `04` | Orbit scene descriptor |
| `08` | Lumen Terrace native pack |
| `10` | Prefetch-aware pack transfer |
| `20` | Apogee Run native pack |

## Scene descriptor

Use `60` to begin, `70 OR digit` to send each low-then-high nibble, `61` to commit, and `62` to launch. A valid descriptor is seven bytes. It starts with `4F 52 01`, then a nonzero little-endian 16-bit scene seed, a palette index 0–2, and CRC-8 over the first six bytes with polynomial `07`, initial zero, and no reflection or final XOR. Each step needs an OK reply.

## Native pack and journal

The [shared command definitions](../experiments/native-cartridge/lumen-terrace/terrace.h) defines the pack-transfer, launch, result-poll, and result-ack commands. [The production cartridge launcher](../experiments/native-cartridge/lumen-terrace/cartridge.c) implements the single-command handshake, prefetch negotiation, format validation, and fallback. [Apogee's pack generator](../experiments/native-cartridge/apogee-run/pack.py) draws the track and livery fields from editable JSON, attaches an eight-byte identity, and includes the pack in the Game Boy ROM.

The ESP32 reads the pack over the mailbox, runs the paired engine, and returns a record. The launcher verifies the record's identity and checksum. It alternates two SRAM journal slots, committing with a marker after the body is written so an interrupted save can fall back to the previous record. Apogee uses SRAM offsets `1F80` and `1FA0`; Lumen Terrace uses `1FC0` and `1FE0`. Custom pack producers must reserve their own SRAM regions.
