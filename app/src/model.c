#include "model.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The plugin's own parser, so the app reads a game's config exactly as the plugin will
#include "toml/toml.h"

// Patchwork's README, "Supported Games"
const PwTitle PW_TITLES[] = {
    {"BCUS98148", 1, "North America", ""},
    {"BCUS98208", 1, "North America", "Game of the Year"},
    {"NPUA80472", 1, "North America", "Digital"},
    {"BCES00141", 1, "Europe", ""},
    {"BCES00611", 1, "Europe", "Game of the Year"},
    {"NPEA00241", 1, "Europe", "Digital"},
    {"BCAS20058", 1, "Asia", ""},
    {"BCAS20078", 1, "Asia", "Game of the Year"},
    {"BCJS30018", 1, "Japan", ""},
    {"NPJA00052", 1, "Japan", "Digital"},
    {"NPHA80092", 1, "Korea", "Digital"},
    {"BCKS10059", 1, "Korea", ""},
    {"BCUS98199", 1, "North America", ""},
    {"BCUS98245", 2, "North America", ""},
    {"BCUS98372", 2, "North America", "Special Edition"},
    {"NPUA80662", 2, "North America", "Digital"},
    {"BCES00850", 2, "Europe", ""},
    {"BCES01345", 2, "Europe", "Special Edition"},
    {"BCES01693", 2, "Europe", "Extras Edition"},
    {"NPEA00324", 2, "Europe", "Digital"},
    {"NPEA00437", 2, "Europe", "Extras Edition, Digital"},
    {"BCES01086", 2, "United Kingdom", ""},
    {"BCES01346", 2, "United Kingdom", "Special Edition"},
    {"BCES01694", 2, "United Kingdom", "Extras Edition"},
    {"BCAS20113", 2, "Asia", ""},
    {"BCAS20201", 2, "Asia", "Special Edition"},
    {"NPHA80161", 2, "Asia", "Digital"},
    {"BCJS30058", 2, "Japan", ""},
    {"BCUS98249", 2, "North America", "Collector's Edition"},
    {"BCUS90260", 2, "North America", "Special Edition"},
    {"BCKS10150", 2, "Korea", ""},
    {"BCUS98362", 3, "North America", ""},
    {"BCUS81138", 3, "Latin America", ""},
    {"NPUA81116", 3, "North America", "Digital"},
    {"BCES01663", 3, "Europe", ""},
    {"BCES02068", 3, "United Kingdom", ""},
    {"NPEA00515", 3, "Europe", "Digital"},
    {"BCAS20322", 3, "Asia", ""},
    {"NPHA80277", 3, "Asia", "Digital"},
    {"BCJS30095", 3, "Japan", ""},
    {"NPJA00123", 3, "Japan", "Digital"},
};
const unsigned PW_TITLE_COUNT = sizeof(PW_TITLES) / sizeof(PW_TITLES[0]);

const PwTitle *pw_title_find(const char *title_id)
{
    for (unsigned i = 0; i < PW_TITLE_COUNT; i++)
        if (strcmp(PW_TITLES[i].title_id, title_id) == 0)
            return &PW_TITLES[i];
    return NULL;
}

const char *pw_series_name(int series)
{
    return series == 1 ? "LittleBigPlanet" : series == 2 ? "LittleBigPlanet 2" : "LittleBigPlanet 3";
}

// src/globals.h's builds: LBP1 01.30, LBP2 01.33, LBP3 01.26, and Japan's LBP3 01.21
const char *pw_supported_version(const PwTitle *title)
{
    if (title->series == 1)
        return "01.30";
    if (title->series == 2)
        return "01.33";
    return strcmp(title->region, "Japan") == 0 ? "01.21" : "01.26";
}

int pw_build_supported(const PwTitle *title, const char *version)
{
    return title && strcmp(version, pw_supported_version(title)) == 0;
}

void pw_copy(char *dst, size_t size, const char *src)
{
    if (size == 0)
        return;
    size_t n = strlen(src);
    if (n >= size)
        n = size - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

// The value as the plugin uses it: without the spaces at its end (prx.c's TrimEnd)
static size_t trimmed_length(const char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n'))
        n--;
    return n;
}

static const char *url_problem(const char *server_url, const char *resource_url, const char *digest_key)
{
    if (trimmed_length(server_url) > PW_SERVER_URL_MAX)
        return "The server URL is too long: the PS3 plugin takes up to 69 characters.";
    size_t resource = trimmed_length(resource_url);
    if (resource && resource_url[resource - 1] == '/')
        resource--;
    if (resource && strncmp(resource_url, "http://", 7) != 0)
        return "The resource URL has to start with http://: the PS3 games add it themselves.";
    if (resource > PW_RESOURCE_URL_MAX)
        return "The resource URL is too long: the PS3 plugin takes up to 69 characters.";
    if (trimmed_length(digest_key) > PW_DIGEST_MAX)
        return "The digest key is too long: the PS3 games take up to 18 characters.";
    return NULL;
}

const char *pw_server_problem(const PwServer *server)
{
    return url_problem(server->url, server->resource_url, server->digest_key);
}

void pw_config_default(PwConfig *config)
{
    memset(config, 0, sizeof(*config));
    // A new console's lobby is protected: with no join key, by a random one no one else has
    config->enable_join_key = 1;
    config->enable_updates = 1;
}

PwConfigResult pw_config_parse(const char *text, PwConfig *config, char *error, size_t error_size)
{
    memset(config, 0, sizeof(*config));
    config->enable_updates = 1;
    if (error_size)
        error[0] = '\0';
    size_t length = strlen(text);
    if (length > PW_CONFIG_MAX_SIZE)
    {
        snprintf(error, error_size, "It's %u bytes, and the plugin reads up to %d", (unsigned)length,
                 PW_CONFIG_MAX_SIZE);
        return PW_CONFIG_TOO_BIG;
    }
    char buffer[PW_CONFIG_MAX_SIZE + 1];
    memcpy(buffer, text, length + 1);
    // As src/prx.c reads it
    char *server_url = NULL, *resource_url = NULL, *join_key = NULL, *digest_key = NULL;
    int enable_join_key = 0, enable_updates = 1;
    TOMLKey keys[] = {
        {"patchwork", "server_url", TOML_STRING, &server_url},
        {"patchwork", "resource_url", TOML_STRING, &resource_url},
        {"patchwork", "join_key", TOML_STRING, &join_key},
        {"patchwork", "digest_key", TOML_STRING, &digest_key},
        {"patchwork", "enable_join_key", TOML_BOOL, &enable_join_key},
        {"updates", "enable_updates", TOML_BOOL, &enable_updates},
    };
    TOMLError parse_error;
    if (TOMLParse(buffer, keys, (int)(sizeof(keys) / sizeof(keys[0])), &parse_error) != TOML_OK)
    {
        snprintf(error, error_size, "Line %d: %s", parse_error.line, parse_error.message);
        return PW_CONFIG_INVALID;
    }
    pw_copy(config->server_url, sizeof(config->server_url), server_url ? server_url : "");
    pw_copy(config->resource_url, sizeof(config->resource_url), resource_url ? resource_url : "");
    pw_copy(config->join_key, sizeof(config->join_key), join_key ? join_key : "");
    pw_copy(config->digest_key, sizeof(config->digest_key), digest_key ? digest_key : "");
    config->enable_join_key = enable_join_key;
    config->enable_updates = enable_updates;
    return PW_CONFIG_OK;
}

void pw_config_use_server(PwConfig *config, const PwServer *server)
{
    pw_copy(config->server_url, sizeof(config->server_url), server ? server->url : "");
    pw_copy(config->resource_url, sizeof(config->resource_url), server ? server->resource_url : "");
    pw_copy(config->digest_key, sizeof(config->digest_key), server ? server->digest_key : "");
}

const char *pw_config_problem(const PwConfig *config)
{
    return url_problem(config->server_url, config->resource_url, config->digest_key);
}

// One value's text: a quoted string (with TOML's escapes), a literal one, or a bare word such as true
static void read_value(const char *at, char *out, size_t size, int *quoted)
{
    size_t n = 0;
    *quoted = 0;
    if (*at == '"' || *at == '\'')
    {
        char quote = *at++;
        *quoted = 1;
        while (*at && *at != quote && *at != '\n')
        {
            char c = *at++;
            if (quote == '"' && c == '\\' && *at)
            {
                char e = *at++;
                c = e == 'n' ? '\n' : e == 't' ? '\t'
                                  : e == 'r'   ? '\r'
                                               : e;
            }
            if (n + 1 < size)
                out[n++] = c;
        }
    }
    else
        while (*at && *at != '\n' && *at != '\r' && *at != '#' && !is_space(*at) && n + 1 < size)
            out[n++] = *at++;
    out[n] = '\0';
}

typedef void (*EachValue)(void *context, const char *section, const char *key, const char *value, int quoted);

static void each_value(const char *text, EachValue each, void *context)
{
    char section[32] = "", key[32], value[PW_URL_SIZE];
    const char *at = text;
    while (*at)
    {
        while (*at == ' ' || *at == '\t')
            at++;
        const char *end = strchr(at, '\n');
        if (!end)
            end = at + strlen(at);
        if (*at == '[')
        {
            // [patchwork], or [[server]] for each saved server
            const char *name = at;
            while (*name == '[')
                name++;
            size_t n = 0;
            while (name + n < end && name[n] != ']' && n + 1 < sizeof(section))
                n++;
            memcpy(section, name, n);
            section[n] = '\0';
            each(context, section, NULL, NULL, 0);
        }
        else if (*at != '#' && *at != '\r' && at < end)
        {
            size_t n = 0;
            while (at + n < end && at[n] != '=' && !is_space(at[n]) && n + 1 < sizeof(key))
                n++;
            memcpy(key, at, n);
            key[n] = '\0';
            const char *equals = memchr(at, '=', (size_t)(end - at));
            if (n && equals)
            {
                const char *v = equals + 1;
                while (*v == ' ' || *v == '\t')
                    v++;
                int quoted;
                read_value(v, value, sizeof(value), &quoted);
                each(context, section, key, value, quoted);
            }
        }
        at = *end ? end + 1 : end;
    }
}

// value as a TOML basic string, quotes included
static int put_string(char *out, size_t size, size_t *length, const char *key, const char *value)
{
    char quoted[PW_URL_SIZE * 2 + 3];
    size_t n = 0;
    quoted[n++] = '"';
    for (const char *c = value; *c && n < sizeof(quoted) - 3; c++)
    {
        // The plugin's parser refuses a control character in a string, and with it the whole file: a
        // tab is escaped, the others (a line break typed in the keyboard) left out
        if ((unsigned char)*c < 0x20 || *c == 0x7f)
        {
            if (*c == '\t')
                quoted[n++] = '\\', quoted[n++] = 't';
            continue;
        }
        if (*c == '"' || *c == '\\')
            quoted[n++] = '\\';
        quoted[n++] = *c;
    }
    quoted[n++] = '"';
    quoted[n] = '\0';
    int written = snprintf(out + *length, size - *length, "%s = %s\n", key, quoted);
    if (written < 0 || (size_t)written >= size - *length)
        return -1;
    *length += (size_t)written;
    return 0;
}

static int put_text(char *out, size_t size, size_t *length, const char *text)
{
    size_t n = strlen(text);
    if (*length + n >= size)
        return -1;
    memcpy(out + *length, text, n + 1);
    *length += n;
    return 0;
}

int pw_config_format(const PwConfig *config, char *out, size_t size)
{
    size_t length = 0;
    if (size == 0 || put_text(out, size, &length, "# Written by the Patchwork app\n[patchwork]\n") < 0)
        return -1;
    // With no server_url the plugin leaves the game's server alone; the join key is kept for next time
    if (config->server_url[0] && put_string(out, size, &length, "server_url", config->server_url) < 0)
        return -1;
    if (config->resource_url[0] && put_string(out, size, &length, "resource_url", config->resource_url) < 0)
        return -1;
    if (config->digest_key[0] && put_string(out, size, &length, "digest_key", config->digest_key) < 0)
        return -1;
    if (put_string(out, size, &length, "join_key", config->join_key) < 0)
        return -1;
    if (put_text(out, size, &length, config->enable_join_key ? "enable_join_key = true\n" : "enable_join_key = false\n") < 0)
        return -1;
    if (put_text(out, size, &length, config->enable_updates ? "\n[updates]\nenable_updates = true\n"
                                                            : "\n[updates]\nenable_updates = false\n") < 0)
        return -1;
    return length > PW_CONFIG_MAX_SIZE ? -1 : (int)length;
}


static void server_value(void *context, const char *section, const char *key, const char *value, int quoted)
{
    PwServerList *list = context;
    (void)quoted;
    if (strcmp(section, "server") != 0)
        return;
    if (!key)
    {
        if (list->count < PW_MAX_SERVERS)
            memset(&list->items[list->count++], 0, sizeof(PwServer));
        return;
    }
    if (!list->count)
        return;
    PwServer *server = &list->items[list->count - 1];
    if (strcmp(key, "name") == 0)
        pw_copy(server->name, sizeof(server->name), value);
    else if (strcmp(key, "url") == 0)
        pw_copy(server->url, sizeof(server->url), value);
    else if (strcmp(key, "resource_url") == 0)
        pw_copy(server->resource_url, sizeof(server->resource_url), value);
    else if (strcmp(key, "digest_key") == 0)
        pw_copy(server->digest_key, sizeof(server->digest_key), value);
}

unsigned pw_servers_parse(const char *text, PwServerList *list)
{
    memset(list, 0, sizeof(*list));
    each_value(text, server_value, list);
    // One with no URL is no server
    unsigned kept = 0;
    for (unsigned i = 0; i < list->count; i++)
        if (list->items[i].url[0])
        {
            if (!list->items[i].name[0])
                pw_url_host(list->items[i].url, list->items[i].name, sizeof(list->items[i].name));
            list->items[kept++] = list->items[i];
        }
    list->count = kept;
    return kept;
}

int pw_servers_format(const PwServerList *list, char *out, size_t size)
{
    size_t length = 0;
    if (size == 0 || put_text(out, size, &length, "# The servers saved in the Patchwork app\n") < 0)
        return -1;
    for (unsigned i = 0; i < list->count; i++)
    {
        const PwServer *server = &list->items[i];
        if (put_text(out, size, &length, "\n[[server]]\n") < 0 || put_string(out, size, &length, "name", server->name) < 0 ||
            put_string(out, size, &length, "url", server->url) < 0 ||
            put_string(out, size, &length, "resource_url", server->resource_url) < 0 ||
            put_string(out, size, &length, "digest_key", server->digest_key) < 0)
            return -1;
    }
    return (int)length;
}

// The same URL, a trailing / aside
static int same_url(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    if (la && a[la - 1] == '/')
        la--;
    if (lb && b[lb - 1] == '/')
        lb--;
    return la == lb && memcmp(a, b, la) == 0;
}

int pw_servers_find(const PwServerList *list, const char *url)
{
    if (!url[0])
        return -1;
    for (unsigned i = 0; i < list->count; i++)
        if (same_url(list->items[i].url, url))
            return (int)i;
    return -1;
}

void pw_url_host(const char *url, char *out, size_t size)
{
    const char *host = strstr(url, "://");
    host = host ? host + 3 : url;
    if (size == 0)
        return;
    size_t n = 0;
    while (host[n] && host[n] != '/' && host[n] != ':' && n + 1 < size)
        n++;
    memcpy(out, host, n);
    out[n] = '\0';
    if (!n)
        pw_copy(out, size, "Server");
}

static unsigned u16(const unsigned char *p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8;
}

static unsigned long u32(const unsigned char *p)
{
    return (unsigned long)p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24;
}

int pw_sfo_string(const unsigned char *sfo, size_t size, const char *key, char *out, size_t out_size)
{
    if (size < 20 || memcmp(sfo, "\0PSF", 4) != 0 || out_size == 0)
        return -1;
    unsigned long keys = u32(sfo + 8), values = u32(sfo + 12), count = u32(sfo + 16);
    for (unsigned long i = 0; i < count; i++)
    {
        size_t entry = 20 + i * 16;
        if (entry + 16 > size)
            return -1;
        unsigned long key_at = keys + u16(sfo + entry), length = u32(sfo + entry + 4);
        unsigned long value_at = values + u32(sfo + entry + 12);
        if (key_at >= size || memchr(sfo + key_at, '\0', size - key_at) == NULL)
            return -1;
        if (strcmp((const char *)sfo + key_at, key) != 0)
            continue;
        // Strings only (format 0x0204, UTF-8 ending in NUL)
        if (u16(sfo + entry + 2) != 0x0204 || value_at > size || length > size - value_at)
            return -1;
        size_t n = 0;
        while (n < length && sfo[value_at + n] && n + 1 < out_size)
        {
            out[n] = (char)sfo[value_at + n];
            n++;
        }
        out[n] = '\0';
        return 0;
    }
    return -1;
}

static unsigned long be32(const unsigned char *p)
{
    return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | p[3];
}

static unsigned long long be64(const unsigned char *p)
{
    return (unsigned long long)be32(p) << 32 | be32(p + 4);
}

int pw_self_npd(const unsigned char *self, size_t size, PwNpd *npd)
{
    memset(npd, 0, sizeof(*npd));
    if (size < 0x68 || memcmp(self, "SCE\0", 4) != 0)
        return -1;
    // The extended header: where the control infos are, and how many bytes they take
    unsigned long long at = be64(self + 0x58), end = at + be64(self + 0x60);
    if (end > size || end < at)
        end = size;
    // Each: type, its size (with these 16 bytes), whether another follows
    while (at + 16 <= end)
    {
        unsigned long type = be32(self + at), length = be32(self + at + 4);
        if (length < 16 || at + length > end)
            break;
        // NPDRM's: "NPD\0", version, licence, app type, content ID (48 bytes)
        if (type == 3 && length >= 0x50 && memcmp(self + at + 0x10, "NPD\0", 4) == 0)
        {
            npd->license = (unsigned)be32(self + at + 0x18);
            memcpy(npd->content_id, self + at + 0x20, 0x30);
            npd->content_id[0x30] = '\0';
            return 1;
        }
        at += length;
    }
    return 0;
}

unsigned long pw_fnv1a(unsigned long hash, const void *data, size_t size)
{
    const unsigned char *p = data;
    for (size_t i = 0; i < size; i++)
        hash = ((hash ^ p[i]) * 16777619u) & 0xffffffffu;
    return hash;
}

int pw_autodiscover_urls(const char *typed, char out[2][PW_URL_SIZE])
{
    char base[PW_URL_SIZE];
    while (*typed == ' ')
        typed++;
    if (!*typed)
        return 0;
    if (strstr(typed, "://"))
        pw_copy(base, sizeof(base), typed);
    else
        snprintf(base, sizeof(base), "https://%s", typed);
    size_t n = strlen(base);
    while (n && (base[n - 1] == '/' || base[n - 1] == ' '))
        base[--n] = '\0';
    // Typed with /autodiscover already: that's the address
    const char *suffix = "/autodiscover";
    size_t sn = strlen(suffix);
    if (n >= sn && strcmp(base + n - sn, suffix) == 0)
        base[n -= sn] = '\0';
    int count = 0;
    snprintf(out[count++], PW_URL_SIZE, "%s/autodiscover", base);
    // Its scheme and host, when there's a path after them
    const char *host = strstr(base, "://") + 3;
    const char *path = strchr(host, '/');
    if (path)
        snprintf(out[count++], PW_URL_SIZE, "%.*s/autodiscover", (int)(path - base), base);
    return count;
}

// The JSON string value of "key" at the reply's top level, unescaped, into out; 0 when found
static int json_string(const char *json, const char *key, char *out, size_t size)
{
    char quoted[64];
    snprintf(quoted, sizeof(quoted), "\"%s\"", key);
    const char *p = strstr(json, quoted);
    if (!p)
        return -1;
    p += strlen(quoted);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;
    if (*p++ != ':')
        return -1;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;
    if (*p++ != '"')
        return -1;
    size_t n = 0;
    while (*p && *p != '"')
    {
        char c = *p++;
        if (c == '\\' && *p)
        {
            char e = *p++;
            c = e == 'n' ? '\n' : e == 't' ? '\t'
                              : e == 'r'   ? '\r'
                              : e == 'b'   ? '\b'
                              : e == 'f'   ? '\f'
                                           : e;
            if (e == 'u')
            {
                // \uXXXX: kept when it's ASCII, else a ?
                unsigned v = 0;
                int i = 0;
                for (; i < 4 && isxdigit((unsigned char)p[i]); i++)
                    v = v * 16 + (unsigned)(isdigit((unsigned char)p[i]) ? p[i] - '0' : (tolower((unsigned char)p[i]) - 'a' + 10));
                p += i;
                c = v && v < 0x80 ? (char)v : '?';
            }
        }
        if (n + 1 < size)
            out[n++] = c;
    }
    if (*p != '"')
        return -1;
    out[n] = '\0';
    return 0;
}

// The part of json inside the object that "key" holds ({...}), into out; 0 when found
static int json_object(const char *json, const char *key, char *out, size_t size)
{
    char quoted[64];
    snprintf(quoted, sizeof(quoted), "\"%s\"", key);
    const char *p = strstr(json, quoted);
    if (!p)
        return -1;
    p += strlen(quoted);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ':')
        p++;
    if (*p != '{')
        return -1;
    // To its closing brace, past any in its strings
    int depth = 0, in_string = 0;
    const char *start = p;
    for (; *p; p++)
    {
        if (in_string)
        {
            if (*p == '\\' && p[1])
                p++;
            else if (*p == '"')
                in_string = 0;
        }
        else if (*p == '"')
            in_string = 1;
        else if (*p == '{')
            depth++;
        else if (*p == '}' && --depth == 0)
            break;
    }
    if (!*p)
        return -1;
    snprintf(out, size, "%.*s", (int)(p - start + 1), start);
    return 0;
}

// The JSON boolean value of "key"; -1 when it has none
static int json_bool(const char *json, const char *key)
{
    char quoted[64];
    snprintf(quoted, sizeof(quoted), "\"%s\"", key);
    const char *p = strstr(json, quoted);
    if (!p)
        return -1;
    p += strlen(quoted);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ':')
        p++;
    return strncmp(p, "true", 4) == 0 ? 1 : strncmp(p, "false", 5) == 0 ? 0
                                                                        : -1;
}

// Where the host in url starts and ends (after any user@, before the port or path)
static void url_host_span(const char *url, const char **start, const char **end)
{
    const char *h = strstr(url, "://");
    h = h ? h + 3 : url;
    const char *e = h;
    while (*e && *e != '/' && *e != '?' && *e != '#')
        e++;
    const char *at = NULL;
    for (const char *c = h; c < e; c++)
        if (*c == '@')
            at = c;
    if (at)
        h = at + 1;
    *start = h;
    *end = e;
}

int pw_autodiscover_parse(const char *json, const char *asked_url, PwAutodiscover *found)
{
    memset(found, 0, sizeof(*found));
    if (!json || json_string(json, "url", found->url, sizeof(found->url)) < 0 || !found->url[0])
        return -1;
    json_string(json, "serverBrand", found->brand, sizeof(found->brand));
    found->custom_digest = json_bool(json, "usesCustomDigestKey") == 1;
    char keys[512];
    if (json_object(json, "digestKeys", keys, sizeof(keys)) == 0 &&
        json_string(keys, "sha1", found->digest_key, sizeof(found->digest_key)) == 0 && found->digest_key[0])
        found->digest_given = 1;
    else
        pw_copy(found->digest_key, sizeof(found->digest_key), found->custom_digest ? "CustomServerDigest" : "");

    // A loopback address: the server's own idea of itself, not one a PS3 can reach
    const char *hs, *he;
    url_host_span(found->url, &hs, &he);
    char host[PW_URL_SIZE];
    snprintf(host, sizeof(host), "%.*s", (int)(he - hs), hs);
    char *port = strrchr(host, ':');
    if (port && host[0] != '[')
        *port = '\0';
    int loopback = strncmp(host, "127.", 4) == 0 || strcmp(host, "localhost") == 0 ||
                   strcmp(host, "0.0.0.0") == 0 || strncmp(host, "[::1]", 5) == 0;
    if (loopback && asked_url)
    {
        // The asked address's scheme and host, then the reply's path
        const char *as, *ae;
        url_host_span(asked_url, &as, &ae);
        char moved[PW_URL_SIZE];
        snprintf(moved, sizeof(moved), "%.*s%s", (int)(ae - asked_url), asked_url, he);
        pw_copy(found->url, sizeof(found->url), moved);
        found->moved = 1;
    }
    size_t n = strlen(found->url);
    while (n && found->url[n - 1] == '/')
        found->url[--n] = '\0';
    return 0;
}
