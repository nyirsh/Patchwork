#include "util.h"

static int LogFP = -1; // The log file, or -1 while it isn't open

char *TrimEnd(char *str)
{
    if (str == NULL)
        return NULL;
    if (*str == '\0')
        return str;

    char *end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end))
        end--;

    // Write new null terminator
    *(end + 1) = '\0';

    return str;
}

// Formats into buf (of MAX_PRINTF_BUF bytes), adding a newline when newline is set, and returns how
// many bytes it holds. A message too long for buf is cut off, newline included: Vsnprintf returns
// the length of the whole message, not of the part that fit, so that can't be used as it is.
static size_t FormatMessage(char *buf, int newline, const char *fmt, va_list args)
{
    // Room for the newline and the 0
    size_t room = MAX_PRINTF_BUF - (newline ? 1 : 0);
    int len = Vsnprintf(buf, room, fmt, args);

    if (len < 0)
    {
        return 0;
    }
    if ((size_t)len >= room)
    {
        len = room - 1;
    }

    if (newline)
    {
        buf[len++] = '\n';
        buf[len] = '\0';
    }
    return len;
}

void Print(const char *fmt, ...)
{
    char print_buf[MAX_PRINTF_BUF];
    va_list args;
    va_start(args, fmt);
    size_t print_len = FormatMessage(print_buf, 0, fmt, args);
    va_end(args);

    sys_tty_write(SYS_TTYP_PPU_STDOUT, print_buf, print_len, NULL);
}

void PrintLn(const char *fmt, ...)
{
    char print_buf[MAX_PRINTF_BUF];
    va_list args;
    va_start(args, fmt);
    size_t print_len = FormatMessage(print_buf, 1, fmt, args);
    va_end(args);

    sys_tty_write(SYS_TTYP_PPU_STDOUT, print_buf, print_len, NULL);
}

// TODO: Implement some type of log level enumerator and automatically print string versions of the variants

void InitLogger()
{
    if (cellFsOpen(DEFAULT_LOG_PATH, CELL_FS_O_WRONLY | CELL_FS_O_CREAT | CELL_FS_O_TRUNC, &LogFP, NULL, 0) != CELL_FS_SUCCEEDED)
    {
        LogFP = -1;
    }
}

void DestroyLogger()
{
    if (LogFP >= 0)
    {
        cellFsClose(LogFP);
        LogFP = -1;
    }
}

static void WriteLog(const char *buf, size_t len)
{
    // Only to the file once it's open: before InitLogger, or if it failed, just the TTY
    if (LogFP >= 0)
    {
        cellFsWrite(LogFP, buf, len, NULL);
    }
    sys_tty_write(SYS_TTYP_PPU_STDOUT, buf, len, NULL);
}

void Log(const char *fmt, ...)
{
    char print_buf[MAX_PRINTF_BUF];
    va_list args;
    va_start(args, fmt);
    size_t print_len = FormatMessage(print_buf, 0, fmt, args);
    va_end(args);

    WriteLog(print_buf, print_len);
}

void LogLn(const char *fmt, ...)
{
    char print_buf[MAX_PRINTF_BUF];
    va_list args;
    va_start(args, fmt);
    size_t print_len = FormatMessage(print_buf, 1, fmt, args);
    va_end(args);

    WriteLog(print_buf, print_len);
}

void ReplaceNext(char *str, char target, char c)
{
    size_t i = 0;
    while (str[i] != target)
    {
        if (str[i] == '\0')
        {
            return;
        }

        i++;
    }

    str[i] = c;
}
