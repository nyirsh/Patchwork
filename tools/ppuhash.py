"""Prints RPCS3's PPU executable hash ("PPU-..."), the key RPCS3 picks patches by, for a decrypted
PS3 executable. It goes in an lbpdefs/ file's ppu_hash.

    python3 tools/ppuhash.py dumps/NPUA80662/EBOOT.elf

It follows ppu_load_exec in RPCS3's rpcs3/Emu/Cell/PPUModule.cpp: a SHA-1 over each program
header's type and flags, and for each LOAD segment with a size in memory also its address, that
size and its bytes from the file, all big-endian as they are in the ELF.
"""
import hashlib
import struct
import sys


def ppu_hash(data):
    if data[:4] != b'\x7fELF' or data[4] != 2 or data[5] != 2:
        raise ValueError('not a decrypted 64-bit big-endian ELF (decrypt it with rpcs3 --decrypt)')
    phoff, = struct.unpack_from('>Q', data, 0x20)
    phentsize, phnum = struct.unpack_from('>HH', data, 0x36)
    sha = hashlib.sha1()
    for i in range(phnum):
        (p_type, p_flags, p_offset, p_vaddr, _p_paddr,
         p_filesz, p_memsz, _p_align) = struct.unpack_from('>IIQQQQQQ', data, phoff + i * phentsize)
        sha.update(struct.pack('>II', p_type, p_flags))
        if p_type == 1 and p_memsz:  # PT_LOAD
            sha.update(struct.pack('>QQ', p_vaddr, p_memsz))
            sha.update(data[p_offset:p_offset + p_filesz])
    return 'PPU-' + sha.hexdigest()


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for path in sys.argv[1:]:
        with open(path, 'rb') as f:
            try:
                print(ppu_hash(f.read()), path)
            except ValueError as e:
                sys.exit(f'{path}: {e}')


if __name__ == '__main__':
    main()
