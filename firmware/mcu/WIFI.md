# Wi-Fi setup

Build the MCU with the persistent Wi-Fi overlay after activating the pinned ESP-IDF toolchain.

```sh
./scripts/build-mcu.sh --persistent-wifi
```

Use this overlay with the matching Orbit FPGA mailbox and SDK partition layout. Provision one 2.4 GHz WPA2 Personal network locally over USB. The MCU starts Wi-Fi when a compatible cartridge opens the bridge. The saved profile is loaded each time the console boots.

1. With the handheld powered on, open its USB serial port at 115200 baud, 8N1, with local echo and session logging off. Use a terminal that sends a single carriage return for Enter, such as `screen` on macOS.
2. At the `mcu>` prompt, enter only `wifi setup`. Wait for each prompt before entering the SSID and passphrase. The SSID must be 1–32 bytes and the passphrase 8–63 printable ASCII characters. Both fields are hidden. Ctrl+C cancels setup. Each field times out after 60 seconds.
3. Run `wifi status` to see whether a profile is saved and the radio is connected. Open Chromatic Home or the BLE Scan cartridge to start Wi-Fi. Run `wifi forget` to remove the saved profile and disconnect it.

The credentials are stored in the console’s existing NVS partition under the `hw_wifi` namespace. Stock-derived builds in this project use unencrypted NVS. Keep full flash or NVS dumps private. The firmware reads the fields outside the command history and prints only status.
