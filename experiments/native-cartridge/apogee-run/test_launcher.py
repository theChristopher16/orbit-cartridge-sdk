"""Exercise the racer ROM's actual GBC mailbox and its SRAM journal."""
from binascii import crc_hqx
from ctypes import CDLL, CFUNCTYPE, Structure, byref, c_bool, c_int, c_size_t, c_uint8, c_uint32, c_uint64, c_void_p
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "lumen-terrace"))
from test_cartridge import play

Size = CFUNCTYPE(c_size_t, c_void_p)
Decode = CFUNCTYPE(c_bool, c_void_p, c_void_p, c_size_t)


class PackFormat(Structure):
    _fields_ = [("size", Size), ("decode", Decode)]


class RaceBridge:
    def __init__(self, library, identity, previous, foreign=False):
        self.core = CDLL(str(library))
        self.core.lt_receive_pack.argtypes = (c_void_p, c_uint8, c_uint32, c_void_p, c_void_p)
        self.core.lt_receive_pack.restype = c_int
        self.format = PackFormat(Size(("ap_package_size", self.core)), Decode(("ap_decode", self.core)))
        self.upload = (c_uint64 * 128)()
        self.course = (c_uint64 * 32)()
        self.previous = previous
        self.identity = identity
        self.operations = []
        self.alien = foreign
        self.cancel = False
        avatar = bytes([identity[0] ^ 1]) + identity[1:] if foreign else identity
        payload = avatar + (965).to_bytes(2, "little") + b"\x01"
        self.save = payload + crc_hqx(payload, 0xffff).to_bytes(2, "little")

    def reply(self, opcode, frame):
        self.operations.append(opcode)
        if opcode == 4:
            return 0x7f
        if opcode == 0x67:
            return 5
        if opcode == 0x68:
            return 1
        if 0x40 <= opcode <= 0x59:
            digit = opcode - 0x40
            return 0x80 | ((self.save[digit // 2] >> (4 * (digit % 2))) & 15)
        result = self.core.lt_receive_pack(self.upload, opcode, frame * 17, byref(self.format), self.course)
        assert result == (3 if opcode == 0x66 else 1), (opcode, result)
        if opcode == 0x66:
            data = bytes(memoryview(self.course).cast("B"))
            assert data[:8] == self.identity
            assert int.from_bytes(data[8:10], "little") == self.previous
        return 1


rom, library, asset = (Path(path).resolve() for path in sys.argv[1:])
identity = asset.read_bytes()[4:12]
with TemporaryDirectory(prefix="apogee-sram-") as sandbox:
    cart = Path(sandbox) / "race.gbc"
    shutil.copyfile(rom, cart)
    journal = cart.with_suffix(".gbc.ram")
    # Keep a populated Lumen Terrace region in the fixture.
    empty = b"\xff" * 0x1fc0 + bytes(range(64))
    journal.write_bytes(empty)
    bridge = play(cart, RaceBridge(library, identity, 0), start_frame=155)
    changed = journal.read_bytes()
    assert changed[0x1fa0] == 0xc7 and changed[0x1fa2:0x1faf] == bridge.save
    assert changed[:0x1fa0] == empty[:0x1fa0]
    assert changed[0x1fb1:] == empty[0x1fb1:]
    play(cart, RaceBridge(library, identity, 965, foreign=True), start_frame=155)
    assert journal.read_bytes() == changed
print("Apogee cartridge uploaded the real race pack, saved a result, restored it on boot and rejected a different cartridge ID.")
