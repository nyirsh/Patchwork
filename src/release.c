#include <string.h>

#include "release.h"

static const char *SkipSpaces(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;
    return p;
}

int FindReleaseTag(const char *json, char *tag, size_t size)
{
    if (!json || !tag || size == 0)
        return 0;

    // The release's own tag_name is a top-level key; GitHub puts no other "tag_name" before it
    const char *p = strstr(json, "\"tag_name\"");
    if (!p)
        return 0;
    p = SkipSpaces(p + strlen("\"tag_name\""));
    if (*p != ':')
        return 0;
    p = SkipSpaces(p + 1);
    if (*p != '"')
        return 0;
    p++;

    // Tags hold no escapes or quotes, so the value ends at the next quote
    const char *end = strchr(p, '"');
    if (!end)
        return 0;

    size_t length = (size_t)(end - p);
    if (length >= size)
        length = size - 1;
    memcpy(tag, p, length);
    tag[length] = '\0';
    return 1;
}

// Reads a run of digits into value; returns where it stopped, or NULL when there were none
static const char *ReadNumber(const char *p, int *value)
{
    if (*p < '0' || *p > '9')
        return NULL;
    int n = 0;
    while (*p >= '0' && *p <= '9')
    {
        if (n > 9999) // No real version gets near this; stop before it can overflow
            return NULL;
        n = n * 10 + (*p - '0');
        p++;
    }
    *value = n;
    return p;
}

int ParseReleaseVersion(const char *tag, int *major, int *minor)
{
    if (!tag)
        return 0;
    if (*tag == 'v' || *tag == 'V')
        tag++;

    int a, b;
    const char *p = ReadNumber(tag, &a);
    if (!p || *p != '.')
        return 0;
    p = ReadNumber(p + 1, &b);
    if (!p)
        return 0;

    *major = a;
    *minor = b;
    return 1;
}

int IsNewerVersion(int major, int minor, int current_major, int current_minor)
{
    if (major != current_major)
        return major > current_major;
    return minor > current_minor;
}
