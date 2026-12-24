#ifndef MEMORY_H
#define MEMORY_H

#include <stdbool.h>
#include <sys/return_code.h>
#include <sys/lv2_syscall.h>
#include <sys/sys_types.h>

#define SC_COBRA_SYSCALL8                               8
#define SYSCALL8_OPCODE_PS3MAPI                    0x7777

int sys_dbg_write_process_memory(sys_pid_t pid, void *destination, void *source, size_t size);
int sys_dbg_read_process_memory(sys_pid_t pid, void *destination, void *source, size_t size);

void WriteProcessMemory(uint32_t pid, void *address, void *data, size_t size);
void ReadProcessMemory(uint32_t pid, void *address, void *data, size_t size);

#endif //MEMORY_H
