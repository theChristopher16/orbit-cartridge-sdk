# Firmware source and licenses

The firmware patches build on the original ModRetro console repositories. Their source license is the GNU General Public License version 3. The text is in [COPYING](COPYING). Read the headers and license files in the pinned source checkouts for component-specific notices. [ModRetro MCU source](https://github.com/ModRetro/oss-chromatic-console-mcu/tree/63ed3b62b16768ad2415c9e3b865b438ca40fcc6) · [ModRetro FPGA source](https://github.com/ModRetro/oss-chromatic-console-fpga/tree/a01aa375147943cbcd4a41f41585220d55e0c28a)

- The FPGA's Game Boy core is the pinned [Gameboy_MiSTer](https://github.com/MiSTer-devel/Gameboy_MiSTer/tree/44f43d5797cf6e67480c156b47974d6f1ca9ce4a) submodule and retains its upstream notices.
- The ESP32 build uses [ESP-IDF](https://github.com/espressif/esp-idf/tree/1b459d9c4950395dec12ce19256c73f9a41e306f) and its components, including NimBLE. The ModRetro application also pins [LVGL 8.4.0](https://github.com/lvgl/lvgl/tree/v8.4.0). Those dependencies retain their own licenses.
- The mailbox and radio SDK derive from the Chromatic Home project. The build patches preserve the mailbox RTL's GPL notice.
- Gowin FPGA Designer is a licensed external build tool. Its runtime, license files, and SDK are obtained separately from Gowin.
