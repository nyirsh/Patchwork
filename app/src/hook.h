// The SPRXPatcher hook, in C: makes a decrypted EBOOT's ELF load an SPRX before the game starts.
#pragma once

// Reads the ELF at in, writes the hooked ELF to out. 0, or a negative step number that failed.
int hook_eboot(const char *in, const char *out, const char *sprx_path);
