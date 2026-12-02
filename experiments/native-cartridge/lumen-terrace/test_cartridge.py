"""Run the GBC launcher with a simulated mailbox backed by the actual ESP game code."""
import argparse
import binascii
import ctypes
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from pyboy import PyBoy

REG_SIGNATURE, REG_COMMAND, REG_REPLY, REG_BUSY = range(0xC300, 0xC304)
SAVE_BYTES = 13
FIRST_SLOT, SECOND_SLOT = 0x1FC0, 0x1FE0


class Bridge:
    def __init__(self, runtime, expects, alien=False, cancel=False, prefetch=False):
        self.engine = ctypes.CDLL(str(runtime))
        for method in ("lt_receive", "lt_start", "lt_step", "lt_save"):
            getattr(self.engine, method).restype = ctypes.c_int if method == "lt_receive" else None
        self.engine.lt_receive.argtypes = [ctypes.c_void_p, ctypes.c_uint8, ctypes.c_uint32, ctypes.c_void_p]
        self.engine.lt_start.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
        self.engine.lt_step.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint8]
        self.engine.lt_save.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
        self.upload = (ctypes.c_uint64 * 128)()
        self.level = (ctypes.c_uint64 * 128)()
        self.expects = expects
        self.alien = alien
        self.cancel = cancel
        self.prefetch = prefetch
        self.operations = []
        self.saved = None
        self.uploaded = None
        self.polls = 0
        self.prepared_frame = None
        self.launch_frame = None

    def reply(self, op, frame):
        self.operations.append(op)
        if op == 4:
            return 0x5F if self.prefetch else 0x4F
        if op == 0x67:
            assert self.saved is not None
            self.polls += 1
            return 4 if self.polls < 3 else 5
        if 0x40 <= op <= 0x59:
            index = op - 0x40
            return 0x80 | ((self.saved[index // 2] >> (4 * (index & 1))) & 15)
        if op == 0x68:
            return 1

        result = self.engine.lt_receive(self.upload, op, frame * 17, self.level)
        if op != 0x66:
            assert result == 1, (hex(op), result)
            if op == 0x65:
                self.prepared_frame = frame
            return 1
        assert result == 3
        self.launch_frame = frame
        self.uploaded = bytes(memoryview(self.level).cast("B")[:11])
        assert self.uploaded[8:11] == self.expects, self.uploaded
        player = (ctypes.c_uint64 * 24)()
        self.engine.lt_start(player, self.level)
        for index in range(5):
            self.engine.lt_step(player, self.level, 8 | (16 if index == 0 else 0))
        for _ in range(7):
            self.engine.lt_step(player, self.level, 0)
        checkpoint = (ctypes.c_uint8 * SAVE_BYTES)()
        self.engine.lt_save(checkpoint, player, self.level)
        self.saved = bytes(checkpoint)
        if self.alien:
            invalid = bytes([checkpoint[0] ^ 1]) + self.saved[1:11]
            self.saved = invalid + binascii.crc_hqx(invalid, 0xFFFF).to_bytes(2, "little")
        return 1


def play(rom, bridge, start_frame=0):
    game = PyBoy(str(rom), window="null", cgb=True, sound_emulated=False)
    game.set_emulation_speed(0)
    game.tick(160, False)
    game.memory[REG_SIGNATURE] = 0xC3
    try:
        for frame in range(2500):
            if frame == start_frame:
                game.button_press("a")
            if frame == start_frame + 4:
                game.button_release("a")
            game.tick(1, False)
            if game.memory[REG_BUSY]:
                op = game.memory[REG_COMMAND]
                game.memory[REG_REPLY] = bridge.reply(op, frame)
                game.memory[REG_BUSY] = 0
                if bridge.cancel and len(bridge.operations) == 12:
                    game.button_press("b")
                if op == 0x68 or (bridge.alien and op == 0x59) or (bridge.cancel and op == 0x69):
                    game.tick(32, False)
                    break
        else:
            raise AssertionError(f"Launcher stopped near opcode {bridge.operations[-1:]}")
    finally:
        game.stop()
    return bridge


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("rom", type=Path)
    parser.add_argument("runtime", type=Path)
    parser.add_argument("asset", type=Path)
    args = parser.parse_args()
    start = args.asset.read_bytes()[12:15]

    with TemporaryDirectory(prefix="terrace-sram-") as temp:
        cart = Path(temp) / "fixture.gbc"
        shutil.copyfile(args.rom, cart)
        sram = cart.with_suffix(".gbc.ram")
        initial = bytearray((i * 73 + 19) & 255 for i in range(8192))
        initial[FIRST_SLOT] = initial[SECOND_SLOT] = 0
        sram.write_bytes(initial)

        first = play(cart, Bridge(args.runtime.resolve(), start))
        written = sram.read_bytes()
        assert written[:FIRST_SLOT] == initial[:FIRST_SLOT]
        assert written[FIRST_SLOT:FIRST_SLOT + 17] == initial[FIRST_SLOT:FIRST_SLOT + 17]
        assert written[SECOND_SLOT] == 0xC7
        assert written[SECOND_SLOT + 2:SECOND_SLOT + 15] == first.saved
        assert first.saved[8:10] != start[:2]
        assert first.saved[10] == 4
        assert written[SECOND_SLOT + 17:] == initial[SECOND_SLOT + 17:]

        waited = play(cart, Bridge(args.runtime.resolve(), first.saved[8:11], alien=True, prefetch=True),
                      start_frame=850)
        assert waited.prepared_frame < 850 - 240
        assert 850 <= waited.launch_frame <= 860
        early = play(cart, Bridge(args.runtime.resolve(), first.saved[8:11], alien=True, prefetch=True),
                     start_frame=120)
        assert early.prepared_frame > 120
        assert early.launch_frame - early.prepared_frame <= 5
        assert sram.read_bytes() == written

        second = play(cart, Bridge(args.runtime.resolve(), first.saved[8:11], alien=True))
        assert second.uploaded[:8] == first.uploaded[:8]
        assert sram.read_bytes() == written

        aborted = play(cart, Bridge(args.runtime.resolve(), first.saved[8:11], cancel=True))
        assert aborted.operations[-1] == 0x69 and 0x66 not in aborted.operations
        assert sram.read_bytes() == written

        interrupted = bytearray(written)
        interrupted[FIRST_SLOT:FIRST_SLOT + 17] = written[SECOND_SLOT:SECOND_SLOT + 17]
        interrupted[FIRST_SLOT + 1] += 1
        for marker in (0, 0xC7):
            interrupted[FIRST_SLOT] = marker
            sram.write_bytes(interrupted)
            reboot = play(cart, Bridge(args.runtime.resolve(), first.saved[8:11], alien=True))
            assert reboot.uploaded[8:11] == first.saved[8:11]
            assert sram.read_bytes() == interrupted
        print("GBC → ESP → cartridge save passed with interrupted writes, upload cancellation, and foreign-avatar rejection.")


if __name__ == "__main__":
    main()
