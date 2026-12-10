"""Reads a decrypted PS3 executable (a 64-bit big-endian ELF, such as RPCS3's --decrypt output) by
virtual address, the addresses the PS3 Patchwork's offsets use. Used by ppcdis.py."""
import struct
class Elf:
    def __init__(self, path):
        self.d = open(path, "rb").read()
        d = self.d
        assert d[:4] == b"\x7fELF" and d[4] == 2 and d[5] == 2, "not a 64-bit big-endian ELF"
        phoff, = struct.unpack_from(">Q", d, 0x20)
        phentsize, phnum = struct.unpack_from(">HH", d, 0x36)
        self.segs = []
        for i in range(phnum):
            t, fl, off, va, pa, fs, ms, al = struct.unpack_from(">IIQQQQQQ", d, phoff + i * phentsize)
            self.segs.append((t, fl, off, va, fs, ms))
    def off(self, va):
        for t, fl, off, sva, fs, ms in self.segs:
            if t == 1 and sva <= va < sva + fs:
                return off + va - sva
        raise ValueError(hex(va))
    def read(self, va, n):
        o = self.off(va); return self.d[o:o + n]
    def word(self, va):
        return struct.unpack(">I", self.read(va, 4))[0]
