"""Verify the production ROM headers and their unmodified emulator fallbacks."""
from pathlib import Path
from tempfile import TemporaryDirectory

from pyboy import PyBoy


def verify_rom(path, color, cart_type, ram, row, cgb_text, dmg_text=None):
    rom = path.read_bytes()
    assert len(rom) == 32768, path
    assert rom[0x143] == color, path
    assert rom[0x147:0x14A] == bytes([cart_type, 0, ram]), path
    assert rom[0x14D] == ((-sum(rom[0x134:0x14D]) - 25) & 0xFF), path
    checksum = sum(rom[:0x14E]) + sum(rom[0x150:])
    assert int.from_bytes(rom[0x14E:0x150], "big") == (checksum & 0xFFFF), path

    with TemporaryDirectory() as sandbox:
        copy = Path(sandbox) / path.name
        copy.write_bytes(rom)
        for cgb, text in ((True, cgb_text), (False, dmg_text)):
            if text is None:
                continue
            app = PyBoy(str(copy), window="null", cgb=cgb, sound_emulated=False)
            try:
                app.set_emulation_speed(0)
                app.tick(180, True)
                # GBDK's default console font starts with ASCII space at tile 256.
                tiles = [app.tilemap_background[x, row] for x in range(1, 19)]
                line = "".join(chr(tile - 224) for tile in tiles).strip()
                assert line == text, (path.name, cgb, line)
            finally:
                app.stop(save=False)
    print(f"{path.name}: headers, checksums, and emulator fallback passed")


build = Path(__file__).resolve().parent.parent / "build"
verify_rom(build / "ble-scan/orbit-ble-scan.gbc", 0x80, 0x00, 0, 6,
           "NO ORBIT BRIDGE", "USE GAME BOY COLOR")
verify_rom(build / "orbit-launcher/chromatic-orbit-demo.gbc", 0x80, 0x19, 0, 14,
           "NO ORBIT BRIDGE", "GAME BOY MODE")
verify_rom(build / "apogee-run/apogee-run.gbc", 0xC0, 0x1B, 2, 11,
           "NEEDS ORBIT")
