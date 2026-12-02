# Shared cartridge transport

Apogee Run uses Lumen Terrace's launcher, pack transport, and journal code. The Apogee build selects its own payload, game capability, title, and save slots in [cartridge.c](cartridge.c). The matching firmware build also compiles the original garden engine so the existing Lumen Terrace cartridge remains supported.
