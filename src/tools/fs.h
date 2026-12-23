#ifndef FS_H
#define FS_H

#include "util.h"

// ReadFile's answer when the file does not fit in the buffer; it returns 1 on success, 0 on
// other failures
#define READ_FILE_TOO_BIG (-1)

int ReadFile(const char *path, char *buf, int buf_size);
void WriteFile(const char *path, const void *buf, const uint64_t size);
int CopyFile(const char *src, const char *dst);

#endif //FS_H