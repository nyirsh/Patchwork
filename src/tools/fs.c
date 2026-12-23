#include <cell/cell_fs.h>

#include "fs.h"

int ReadFile(const char *path, char *buf, int buf_size)
{
    int fp;

    if (buf_size <= 0)
    {
        return 0;
    }
    memset(buf, 0, buf_size);

    CellFsErrno err = cellFsOpen(path, CELL_FS_O_RDONLY, &fp, NULL, 0);
    if (err != CELL_FS_SUCCEEDED)
    {
        return 0;
    }

    CellFsStat stat;
    err = cellFsFstat(fp, &stat);
    if (err != CELL_FS_SUCCEEDED)
    {
        LogLn("Failed to get the size of %s", path);
        cellFsClose(fp);
        return 0;
    }
    if (stat.st_size >= (uint64_t)buf_size)
    {
        LogLn("%s is too big: %d bytes, at most %d fit", path, (int)stat.st_size, buf_size - 1);
        cellFsClose(fp);
        return READ_FILE_TOO_BIG;
    }

    // One byte short of the buffer, so it always ends in a 0
    uint64_t read = 0;
    err = cellFsRead(fp, buf, buf_size - 1, &read);
    cellFsClose(fp);
    if (err != CELL_FS_SUCCEEDED)
    {
        ERROR_DIALOG("Failed to read file");
        return 0;
    }
    buf[read] = '\0';

    return 1;
}

void WriteFile(const char *path, const void *buf, const uint64_t size)
{
    int fp;

    CellFsErrno err = cellFsOpen(path, CELL_FS_O_WRONLY | CELL_FS_O_CREAT | CELL_FS_O_TRUNC, &fp, NULL, 0);
    if (err != CELL_FS_SUCCEEDED)
    {
        goto fail;
    }

    cellFsWrite(fp, buf, size, NULL);

fail:
    cellFsClose(fp);
}

int CopyFile(const char *src, const char *dst)
{
    int src_fd;
    int dst_fd;
    CellFsErrno err;

    err = cellFsOpen(src, CELL_FS_O_RDONLY, &src_fd, NULL, 0);
    if (err != CELL_FS_SUCCEEDED)
    {
        return 0;
    }

    err = cellFsOpen(dst, CELL_FS_O_WRONLY | CELL_FS_O_CREAT | CELL_FS_O_TRUNC, &dst_fd, NULL, 0);
    if (err != CELL_FS_SUCCEEDED)
    {
        cellFsClose(src_fd);
        return 0;
    }

    char buffer[2048];

    while (1)
    {
        uint64_t read = 0;
        err = cellFsRead(src_fd, buffer, sizeof(buffer), &read);

        if (err != CELL_FS_SUCCEEDED)
        {
            cellFsClose(src_fd);
            cellFsClose(dst_fd);
            return -1;
        }

        if (read == 0)
        {
            break;
        }

        uint64_t offset = 0;

        while (offset < read)
        {
            uint64_t written = 0;

            err = cellFsWrite(dst_fd, buffer + offset, read - offset, &written);

            if (err != CELL_FS_SUCCEEDED || written == 0)
            {
                cellFsClose(src_fd);
                cellFsClose(dst_fd);
                return -1;
            }

            offset += written;
        }
    }

    cellFsClose(src_fd);
    cellFsClose(dst_fd);

    return 0;
}