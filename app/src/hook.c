// The SPRXPatcher hook (github.com/LittleBigRefresh/SPRXPatcher, from NotNite/SPRXPatcher), ported to C
// byte for byte: the ELF it writes is the one Refresher writes. It
//   - zeroes the old program headers (they move to the end) and keeps every section where it was,
//   - appends, page-aligned, prx_loader: it loads and starts the SPRX (sys_prx_load_module and
//     sys_prx_start_module), runs the entry point's first 4 instructions and jumps back after them,
//   - appends the section headers and then the program headers, each with one more entry for the
//     loader, which is mapped at 0x13370000,
//   - replaces the entry point's first 4 instructions with a jump to the loader.
// Unlike SPRXPatcher it refuses an ELF that's already hooked, and one whose first 4 instructions
// branch relatively (they would run from the loader, at another address).
#include "hook.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define LOADER_VA 0x13370000u
#define EHDR_SIZE 0x40
#define PHDR_SIZE 0x38
#define SHDR_SIZE 0x40

// prx_loader.bin from SPRXPatcher, assembled from its prx_loader.S: 376 bytes, sha256 0148497d...e78c484b.
// Its last 4 instructions are nops, for the entry point's.
// SPRXPatcher is (c) 2024 NotNite, under the MIT License: ../LICENSE-SPRXPatcher.
static const uint8_t prx_loader[] = {
	0xf8, 0x01, 0x00, 0x50, 0xf8, 0x21, 0x00, 0x58, 0xf8, 0x41, 0x00, 0x60, 0xf8, 0x61, 0x00, 0x68,
	0xf8, 0x81, 0x00, 0x70, 0xf8, 0xa1, 0x00, 0x78, 0xf8, 0xc1, 0x00, 0x80, 0xf8, 0xe1, 0x00, 0x88,
	0xf9, 0x01, 0x00, 0x90, 0xf9, 0x21, 0x00, 0x98, 0xf9, 0x41, 0x00, 0xa0, 0xf9, 0x61, 0x00, 0xa8,
	0xf9, 0x81, 0x00, 0xb0, 0xf9, 0xa1, 0x00, 0xb8, 0xf9, 0xc1, 0x00, 0xc0, 0xf9, 0xe1, 0x00, 0xc8,
	0xfa, 0x01, 0x00, 0xd0, 0xfa, 0x21, 0x00, 0xd8, 0xfa, 0x41, 0x00, 0xe0, 0xfa, 0x61, 0x00, 0xe8,
	0xfa, 0x81, 0x00, 0xf0, 0xfa, 0xa1, 0x00, 0xf8, 0xfa, 0xc1, 0x01, 0x00, 0xfa, 0xe1, 0x01, 0x08,
	0xfb, 0x01, 0x01, 0x10, 0xfb, 0x21, 0x01, 0x18, 0xfb, 0x41, 0x01, 0x20, 0xfb, 0x61, 0x01, 0x28,
	0xfb, 0x81, 0x01, 0x30, 0xfb, 0xa1, 0x01, 0x38, 0xfb, 0xc1, 0x01, 0x40, 0xfb, 0xe1, 0x01, 0x48,
	0x3c, 0x60, 0x12, 0x34, 0x60, 0x63, 0x56, 0x78, 0x38, 0x80, 0x00, 0x00, 0x38, 0xa0, 0x00, 0x00,
	0x39, 0x60, 0x01, 0xe0, 0x44, 0x00, 0x00, 0x02, 0x39, 0x60, 0x00, 0x28, 0xf9, 0x61, 0x00, 0x40,
	0x39, 0x60, 0x00, 0x01, 0xf9, 0x61, 0x00, 0x48, 0x39, 0x60, 0xff, 0xff, 0xf9, 0x61, 0x00, 0x50,
	0x7c, 0x63, 0x07, 0xb4, 0x38, 0x80, 0x00, 0x00, 0x38, 0xa1, 0x00, 0x40, 0x39, 0x60, 0x01, 0xe1,
	0x44, 0x00, 0x00, 0x02, 0xe9, 0x61, 0x00, 0x50, 0x2c, 0x2b, 0xff, 0xff, 0x41, 0x82, 0x00, 0x18,
	0x79, 0x69, 0x00, 0x20, 0x80, 0x09, 0x00, 0x00, 0x80, 0x49, 0x00, 0x04, 0x7c, 0x09, 0x03, 0xa6,
	0x4e, 0x80, 0x04, 0x21, 0xe8, 0x01, 0x00, 0x50, 0xe8, 0x21, 0x00, 0x58, 0xe8, 0x41, 0x00, 0x60,
	0xe8, 0x61, 0x00, 0x68, 0xe8, 0x81, 0x00, 0x70, 0xe8, 0xa1, 0x00, 0x78, 0xe8, 0xc1, 0x00, 0x80,
	0xe8, 0xe1, 0x00, 0x88, 0xe9, 0x01, 0x00, 0x90, 0xe9, 0x21, 0x00, 0x98, 0xe9, 0x41, 0x00, 0xa0,
	0xe9, 0x61, 0x00, 0xa8, 0xe9, 0x81, 0x00, 0xb0, 0xe9, 0xa1, 0x00, 0xb8, 0xe9, 0xc1, 0x00, 0xc0,
	0xe9, 0xe1, 0x00, 0xc8, 0xea, 0x01, 0x00, 0xd0, 0xea, 0x21, 0x00, 0xd8, 0xea, 0x41, 0x00, 0xe0,
	0xea, 0x61, 0x00, 0xe8, 0xea, 0x81, 0x00, 0xf0, 0xea, 0xa1, 0x00, 0xf8, 0xea, 0xc1, 0x01, 0x00,
	0xea, 0xe1, 0x01, 0x08, 0xeb, 0x01, 0x01, 0x10, 0xeb, 0x21, 0x01, 0x18, 0xeb, 0x41, 0x01, 0x20,
	0xeb, 0x61, 0x01, 0x28, 0xeb, 0x81, 0x01, 0x30, 0xeb, 0xa1, 0x01, 0x38, 0xeb, 0xc1, 0x01, 0x40,
	0xeb, 0xe1, 0x01, 0x48, 0x38, 0x21, 0x01, 0x50, 0x60, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00,
	0x60, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00,
};
// Where prx_loader takes the SPRX path's address: lis r3, hi / ori r3, r3, lo
#define LOADER_PATH_HI 0x82
#define LOADER_PATH_LO 0x86

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint64_t be64(const uint8_t *p) { return (uint64_t)be32(p) << 32 | be32(p + 4); }
static void put16(uint8_t *p, uint16_t v) { p[0] = v >> 8; p[1] = (uint8_t)v; }
static void put32(uint8_t *p, uint32_t v) { put16(p, v >> 16); put16(p + 2, (uint16_t)v); }
static void put64(uint8_t *p, uint64_t v) { put32(p, (uint32_t)(v >> 32)); put32(p + 4, (uint32_t)v); }

// lis r11, hi; ori r11, r11, lo; mtctr r11; bctr
static void jump_to(uint8_t *p, uint32_t address) {
	put32(p, 0x3D600000 | address >> 16);
	put32(p + 4, 0x616B0000 | (address & 0xFFFF));
	put32(p + 8, 0x7D6903A6);
	put32(p + 12, 0x4E800420);
}

// SPRXPatcher's VirtualAddressToOffset: the first section holding the address
static long va_to_offset(const uint8_t *elf, uint64_t va) {
	uint64_t shoff = be64(elf + 0x28);
	uint16_t shnum = be16(elf + 0x3C);
	for (uint16_t i = 0; i < shnum; i++) {
		const uint8_t *sh = elf + shoff + (uint64_t)i * SHDR_SIZE;
		uint64_t addr = be64(sh + 0x10), offset = be64(sh + 0x18), size = be64(sh + 0x20);
		if (addr <= va && va < addr + size)
			return (long)(offset + (va - addr));
	}
	return -1;
}

// A relative branch (b, bc without AA) would land elsewhere when run from the loader
static int is_relative_branch(uint32_t insn) {
	uint32_t op = insn >> 26;
	return (op == 18 || op == 16) && !(insn & 2);
}

int hook_eboot(const char *in, const char *out, const char *sprx_path) {
	FILE *f = fopen(in, "rb");
	if (!f)
		return -1;
	fseek(f, 0, SEEK_END);
	long len = ftell(f);
	fseek(f, 0, SEEK_SET);
	size_t path_len = strlen(sprx_path) + 1;
	size_t loader_len = sizeof prx_loader + 16 + path_len;
	// The original, the loader page(s), both header tables, each one entry longer
	size_t cap = (size_t)len + 0x2000 + loader_len + 0x10000;
	uint8_t *elf = malloc(cap);
	if (!elf || len < EHDR_SIZE || fread(elf, 1, (size_t)len, f) != (size_t)len) {
		fclose(f);
		free(elf);
		return -2;
	}
	fclose(f);

	// A big-endian 64-bit PPC executable
	if (memcmp(elf, "\x7f" "ELF\x02\x02", 6) != 0 || be16(elf + 0x10) != 2 || be16(elf + 0x12) != 0x15) {
		free(elf);
		return -3;
	}
	uint64_t entry = be64(elf + 0x18), phoff = be64(elf + 0x20), shoff = be64(elf + 0x28);
	uint16_t phnum = be16(elf + 0x38), shnum = be16(elf + 0x3C);
	if (phoff + (uint64_t)phnum * PHDR_SIZE > (uint64_t)len || shoff + (uint64_t)shnum * SHDR_SIZE > (uint64_t)len) {
		free(elf);
		return -3;
	}
	for (uint16_t i = 0; i < phnum; i++)
		if (be64(elf + phoff + (uint64_t)i * PHDR_SIZE + 0x10) == LOADER_VA) {
			free(elf);
			return -4; // already hooked
		}

	// The entry point is a function descriptor: its first word is the code's address
	long desc = va_to_offset(elf, entry);
	if (desc < 0 || desc + 4 > len) {
		free(elf);
		return -5;
	}
	uint32_t code = be32(elf + desc);
	long code_off = va_to_offset(elf, code);
	if (code_off < 0 || code_off + 16 > len) {
		free(elf);
		return -5;
	}
	uint32_t insns[4];
	for (int i = 0; i < 4; i++) {
		insns[i] = be32(elf + code_off + i * 4);
		if (is_relative_branch(insns[i])) {
			free(elf);
			return -6;
		}
	}

	// Zero from the ELF header to the old program headers' end, then put the sections back
	uint64_t ph_end = phoff + (uint64_t)phnum * PHDR_SIZE;
	if (ph_end > EHDR_SIZE) {
		uint8_t *saved = malloc(ph_end);
		if (!saved) {
			free(elf);
			return -2;
		}
		memcpy(saved, elf, ph_end);
		memset(elf + EHDR_SIZE, 0, ph_end - EHDR_SIZE);
		for (uint16_t i = 0; i < shnum; i++) {
			const uint8_t *sh = elf + shoff + (uint64_t)i * SHDR_SIZE;
			uint64_t offset = be64(sh + 0x18), size = be64(sh + 0x20);
			for (uint64_t b = offset; b < offset + size && b < ph_end; b++)
				if (b >= EHDR_SIZE)
					elf[b] = saved[b];
		}
		free(saved);
	}

	// The loader, page-aligned at the end: prx_loader, the entry point's 4 instructions in its 4 nops,
	// the jump back after them, the SPRX path
	size_t pos = ((size_t)len + 0xFFF) & ~(size_t)0xFFF;
	memset(elf + len, 0, pos - (size_t)len);
	uint64_t loader_off = pos;
	uint8_t *loader = elf + pos;
	memcpy(loader, prx_loader, sizeof prx_loader);
	for (int i = 0; i < 4; i++)
		put32(loader + sizeof prx_loader - 16 + i * 4, insns[i]);
	jump_to(loader + sizeof prx_loader, code + 16);
	memcpy(loader + sizeof prx_loader + 16, sprx_path, path_len);
	uint32_t path_va = LOADER_VA + (uint32_t)(sizeof prx_loader + 16);
	put16(loader + LOADER_PATH_HI, path_va >> 16);
	put16(loader + LOADER_PATH_LO, path_va & 0xFFFF);
	pos += loader_len;
	size_t aligned = (pos + 0xFFF) & ~(size_t)0xFFF;
	memset(elf + pos, 0, aligned - pos);
	pos = aligned;

	// The section headers, and one for the loader
	uint64_t new_shoff = pos;
	memmove(elf + pos, elf + shoff, (size_t)shnum * SHDR_SIZE);
	pos += (size_t)shnum * SHDR_SIZE;
	uint8_t *sh = elf + pos;
	memset(sh, 0, SHDR_SIZE);
	put32(sh + 0x04, 1);               // PROGBITS
	put64(sh + 0x08, 0x2 | 0x4);       // ALLOC | EXECINSTR
	put64(sh + 0x10, LOADER_VA);
	put64(sh + 0x18, loader_off);
	put64(sh + 0x20, loader_len);
	put64(sh + 0x30, 1);               // alignment
	pos += SHDR_SIZE;

	// The program headers, and one for the loader. Its physical address is its file offset, as
	// SPRXPatcher writes it
	uint64_t new_phoff = pos;
	// The old ones were zeroed above: read them from the original file
	f = fopen(in, "rb");
	if (!f || fseek(f, (long)phoff, SEEK_SET) != 0 || fread(elf + pos, 1, (size_t)phnum * PHDR_SIZE, f) != (size_t)phnum * PHDR_SIZE) {
		if (f)
			fclose(f);
		free(elf);
		return -2;
	}
	fclose(f);
	pos += (size_t)phnum * PHDR_SIZE;
	uint8_t *ph = elf + pos;
	put32(ph + 0x00, 1);               // LOAD
	put32(ph + 0x04, 0x4 | 0x1);       // R | X
	put64(ph + 0x08, loader_off);
	put64(ph + 0x10, LOADER_VA);
	put64(ph + 0x18, loader_off);
	put64(ph + 0x20, loader_len);
	put64(ph + 0x28, loader_len);
	put64(ph + 0x30, 0x1000);
	pos += PHDR_SIZE;

	// The entry point jumps to the loader
	jump_to(elf + code_off, LOADER_VA);
	put64(elf + 0x20, new_phoff);
	put64(elf + 0x28, new_shoff);
	put16(elf + 0x38, (uint16_t)(phnum + 1));
	put16(elf + 0x3C, (uint16_t)(shnum + 1));

	f = fopen(out, "wb");
	int rc = 0;
	if (!f || fwrite(elf, 1, pos, f) != pos)
		rc = -7;
	if (f && fclose(f) != 0)
		rc = -7;
	free(elf);
	return rc;
}
