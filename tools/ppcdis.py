"""A small PowerPC (Cell PPU) disassembler, for reading the PS3 games' code around the PS3
Patchwork's patches without other tools. It knows the instructions LBP's code uses most; anything
else is printed as a raw word.

    python3 tools/ppcdis.py dumps/NPUA80662/EBOOT.elf 0x285fb8 0x28602c

START and END are virtual addresses, in hex. Decrypt the EBOOT first, with RPCS3:
rpcs3 --decrypt EBOOT.BIN writes EBOOT.elf next to it."""
import struct, sys
from ps3elf import Elf

def sx(v, bits):
    return v - (1 << bits) if v & (1 << (bits - 1)) else v

CR_COND = {(12, 0): "blt", (12, 1): "bgt", (12, 2): "beq", (4, 0): "bge", (4, 1): "ble", (4, 2): "bne"}

def dis(w, pc):
    op = w >> 26
    rD = (w >> 21) & 31; rA = (w >> 16) & 31; rB = (w >> 11) & 31
    simm = sx(w & 0xffff, 16); uimm = w & 0xffff
    if op == 18:
        li = sx(w & 0x3fffffc, 26); aa = (w >> 1) & 1; lk = w & 1
        tgt = li if aa else pc + li
        return f"b{'l' if lk else ''}{'a' if aa else ''} 0x{tgt & 0xffffffff:x}"
    if op == 16:
        bo = rD; bi = rA; bd = sx(w & 0xfffc, 16); aa = (w >> 1) & 1; lk = w & 1
        tgt = bd if aa else pc + bd
        cr = bi // 4; c = bi % 4
        name = CR_COND.get((bo & 0x1c if bo & 0x10 == 0 else bo, c)) or CR_COND.get((bo & ~3 & 0x1f, c))
        if bo in (12, 13, 14, 15): name = CR_COND.get((12, c))
        elif bo in (4, 5, 6, 7): name = CR_COND.get((4, c))
        elif bo == 16: name = "bdnz"
        elif bo == 20: name = "b"
        if name is None: name = f"bc {bo},{bi},"
        return f"{name}{'l' if lk else ''} cr{cr}, 0x{tgt & 0xffffffff:x}"
    if op == 19:
        xo = (w >> 1) & 0x3ff; lk = w & 1
        if xo == 16: return "blr" if rD == 20 else f"bclr {rD},{rA}"
        if xo == 528: return "bctr" + ("l" if lk else "")
        if xo == 150: return "isync"
        return f".word 0x{w:08x}  # op19 xo={xo}"
    if op == 14: return f"li r{rD}, {simm}" if rA == 0 else f"addi r{rD}, r{rA}, {simm}"
    if op == 15: return f"lis r{rD}, 0x{uimm:x}" if rA == 0 else f"addis r{rD}, r{rA}, 0x{uimm:x}"
    if op == 12: return f"addic r{rD}, r{rA}, {simm}"
    if op == 13: return f"addic. r{rD}, r{rA}, {simm}"
    if op == 8: return f"subfic r{rD}, r{rA}, {simm}"
    if op == 7: return f"mulli r{rD}, r{rA}, {simm}"
    if op == 24: return "nop" if w == 0x60000000 else f"ori r{rA}, r{rD}, 0x{uimm:x}"
    if op == 25: return f"oris r{rA}, r{rD}, 0x{uimm:x}"
    if op == 26: return f"xori r{rA}, r{rD}, 0x{uimm:x}"
    if op == 28: return f"andi. r{rA}, r{rD}, 0x{uimm:x}"
    if op == 11: return f"cmp{'d' if (w >> 21) & 1 else 'w'}i cr{rD >> 2}, r{rA}, {simm}"
    if op == 10: return f"cmpl{'d' if (w >> 21) & 1 else 'w'}i cr{rD >> 2}, r{rA}, 0x{uimm:x}"
    loads = {32: "lwz", 33: "lwzu", 34: "lbz", 35: "lbzu", 40: "lhz", 42: "lha", 36: "stw", 37: "stwu",
             38: "stb", 44: "sth", 48: "lfs", 50: "lfd", 52: "stfs", 54: "stfd"}
    if op in loads:
        f = "f" if op in (48, 50, 52, 54) else "r"
        return f"{loads[op]} {f}{rD}, {simm}(r{rA})"
    if op == 58:
        ds = sx(w & 0xfffc, 16); k = w & 3
        return f"{['ld', 'ldu', 'lwa', '?'][k]} r{rD}, {ds}(r{rA})"
    if op == 62:
        ds = sx(w & 0xfffc, 16); k = w & 3
        return f"{['std', 'stdu', '?', '?'][k]} r{rD}, {ds}(r{rA})"
    if op == 21:
        sh = rB; mb = (w >> 6) & 31; me = (w >> 1) & 31; rc = "." if w & 1 else ""
        if sh == 0 and me == 31: return f"clrlwi{rc} r{rA}, r{rD}, {mb}"
        return f"rlwinm{rc} r{rA}, r{rD}, {sh}, {mb}, {me}"
    if op == 30:
        xo = (w >> 2) & 7
        sh = rB | (((w >> 1) & 1) << 5)
        mb = ((w >> 6) & 31) | (((w >> 5) & 1) << 5)
        rc = "." if w & 1 else ""
        if xo == 0:
            if sh == 0: return f"clrldi{rc} r{rA}, r{rD}, {mb}"
            return f"rldicl{rc} r{rA}, r{rD}, {sh}, {mb}"
        if xo == 1: return f"rldicr{rc} r{rA}, r{rD}, {sh}, {mb}"
        return f".word 0x{w:08x}  # op30"
    if op == 31:
        xo = (w >> 1) & 0x3ff; rc = "." if w & 1 else ""
        if xo == 444: return f"mr r{rA}, r{rD}" if rD == rB else f"or{rc} r{rA}, r{rD}, r{rB}"
        if xo == 0: return f"cmp{'d' if (w >> 21) & 1 else 'w'} cr{rD >> 2}, r{rA}, r{rB}"
        if xo == 32: return f"cmpl{'d' if (w >> 21) & 1 else 'w'} cr{rD >> 2}, r{rA}, r{rB}"
        if xo == 339:
            spr = ((w >> 16) & 31) | (((w >> 11) & 31) << 5)
            return {8: f"mflr r{rD}", 9: f"mfctr r{rD}"}.get(spr, f"mfspr r{rD}, {spr}")
        if xo == 467:
            spr = ((w >> 16) & 31) | (((w >> 11) & 31) << 5)
            return {8: f"mtlr r{rD}", 9: f"mtctr r{rD}"}.get(spr, f"mtspr {spr}, r{rD}")
        if xo == 19: return f"mfcr r{rD}"
        if xo == 144: return f"mtcrf r{rD}"
        if xo == 986: return f"extsw{rc} r{rA}, r{rD}"
        if xo == 954: return f"extsb{rc} r{rA}, r{rD}"
        if xo == 922: return f"extsh{rc} r{rA}, r{rD}"
        if xo == 28: return f"and{rc} r{rA}, r{rD}, r{rB}"
        if xo == 316: return f"xor{rc} r{rA}, r{rD}, r{rB}"
        if xo == 124: return f"nor{rc} r{rA}, r{rD}, r{rB}"
        if xo == 266: return f"add{rc} r{rD}, r{rA}, r{rB}"
        if xo == 40: return f"subf{rc} r{rD}, r{rA}, r{rB}"
        if xo == 104: return f"neg{rc} r{rD}, r{rA}"
        if xo == 23: return f"lwzx r{rD}, r{rA}, r{rB}"
        if xo == 87: return f"lbzx r{rD}, r{rA}, r{rB}"
        if xo == 151: return f"stwx r{rD}, r{rA}, r{rB}"
        if xo == 21: return f"ldx r{rD}, r{rA}, r{rB}"
        if xo == 26: return f"cntlzw{rc} r{rA}, r{rD}"
        if xo == 24: return f"slw{rc} r{rA}, r{rD}, r{rB}"
        if xo == 536: return f"srw{rc} r{rA}, r{rD}, r{rB}"
        if xo == 824: return f"srawi{rc} r{rA}, r{rD}, {rB}"
        if xo == 235: return f"mullw{rc} r{rD}, r{rA}, r{rB}"
        if xo == 598: return "sync"
        return f".word 0x{w:08x}  # op31 xo={xo}"
    return f".word 0x{w:08x}  # op{op}"

if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    e = Elf(sys.argv[1])
    start, end = int(sys.argv[2], 16), int(sys.argv[3], 16)
    for pc in range(start, end, 4):
        w = e.word(pc)
        print(f"{pc:08x}: {w:08x}  {dis(w, pc)}")
