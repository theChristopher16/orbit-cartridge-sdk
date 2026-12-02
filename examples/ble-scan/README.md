# BLE Scan

A 32 KiB Game Boy Color-compatible ROM that reads the Orbit API version, checks for passive BLE support, and shows live Wi-Fi association status. Press **A** to scan. The firmware listens for advertisements for three seconds and returns a count from 0 to 127. Press **B** to abandon the pending reply. An ESP32 scan already in progress can finish in the background.

Run `make` in this directory with GBDK's `lcc` on PATH, or build all examples with `make roms` from the repo root. See [firmware requirements and Wi-Fi setup](../../docs/firmware.md). The count is a snapshot of observed advertisements with duplicate filtering. A device may use multiple addresses, and some nearby devices may be silent during the scan.
