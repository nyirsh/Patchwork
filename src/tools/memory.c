#include <stdint.h>
#include <string.h>

#include "memory.h"

// Use sys_dbg_write_process_memory() by default for RPCS3,
// it has basic memory page functionality and will crash on 
// illegal accesses. Fall back to memcpy() so that PS3 users 
// don't gotta disable syscalls if they cant use the debug syscall

int UseSyscalls = true;

int sys_dbg_write_process_memory(sys_pid_t pid, void *destination, void *source, size_t size)
{
    system_call_4(905, pid, (uintptr_t)destination, size, (uintptr_t)source);
    return_to_user_prog(int);
}

int sys_dbg_read_process_memory(sys_pid_t pid, void *destination, void *source, size_t size)
{
    system_call_4(904, pid, (uintptr_t)destination, size, (uintptr_t)source);
    return_to_user_prog(int);
}

void WriteProcessMemory(uint32_t pid, void *address, void *data, size_t size)
{
    if (UseSyscalls)
    {
        int canWrite = sys_dbg_write_process_memory(pid, address, data, size);
        if (canWrite == SUCCEEDED)
            return;
    }

    UseSyscalls = false;
    memcpy(address, data, size);
}

void ReadProcessMemory(uint32_t pid, void *address, void *data, size_t size)
{
    if (UseSyscalls)
    {
        int canRead = sys_dbg_read_process_memory(pid, address, data, size);
        if (canRead == SUCCEEDED)
            return;
    }

    UseSyscalls = false;
    memcpy(address, data, size);
}