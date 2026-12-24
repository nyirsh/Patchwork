// The glyph cache: each character at each size rasterised once by the backend, its image kept at its
// own size. After vitals' app (shared/app/font.c), with UTF-8 and the pen's advance kept in fractions
#include "font.h"

#include <stdlib.h>
#include <string.h>

#define CACHE_SIZE 2048

typedef struct
{
    unsigned code, size;
    int valid;
    FontGlyph glyph;
} CachedGlyph;

static CachedGlyph *cache;
static uint8_t *scratch;

int font_init(void)
{
    int rc = font_backend_init();
    if (rc < 0)
        return rc;
    cache = calloc(CACHE_SIZE, sizeof(*cache));
    scratch = malloc(FONT_GLYPH_SIDE * FONT_GLYPH_SIDE);
    if (!cache || !scratch)
    {
        font_close();
        return -1;
    }
    return 0;
}

void font_close(void)
{
    for (unsigned i = 0; cache && i < CACHE_SIZE; i++)
        free(cache[i].glyph.alpha);
    free(cache);
    free(scratch);
    cache = NULL;
    scratch = NULL;
    font_backend_close();
}

// A hash of code and size: where to look first
static unsigned slot_of(unsigned code, unsigned size)
{
    return (code * 31u + size * 7u) % CACHE_SIZE;
}

const FontGlyph *font_glyph(unsigned code, unsigned size)
{
    if (!cache || size < FONT_MIN_SIZE || size > FONT_MAX_SIZE)
        return NULL;
    if (code < 32)
        code = '?';
    unsigned start = slot_of(code, size);
    for (unsigned n = 0; n < CACHE_SIZE; n++)
    {
        CachedGlyph *c = &cache[(start + n) % CACHE_SIZE];
        if (!c->valid)
            break;
        if (c->code == code && c->size == size)
            return &c->glyph;
    }
    // A free slot near its hash, else the oldest one taken over
    CachedGlyph *c = NULL;
    for (unsigned n = 0; n < CACHE_SIZE && !c; n++)
        if (!cache[(start + n) % CACHE_SIZE].valid)
            c = &cache[(start + n) % CACHE_SIZE];
    if (!c)
    {
        // Full: start again, as every size of every screen fits many times over
        for (unsigned i = 0; i < CACHE_SIZE; i++)
        {
            free(cache[i].glyph.alpha);
            memset(&cache[i], 0, sizeof(cache[i]));
        }
        c = &cache[start];
    }
    FontGlyph raster;
    memset(&raster, 0, sizeof(raster));
    memset(scratch, 0, FONT_GLYPH_SIDE * FONT_GLYPH_SIDE);
    raster.alpha = scratch;
    if (font_backend_raster(code, size, &raster) < 0 || raster.width < 0 || raster.height < 0 ||
        raster.width > FONT_GLYPH_SIDE || raster.height > FONT_GLYPH_SIDE)
    {
        // A character the font hasn't: a question mark in its place
        return code != '?' ? font_glyph('?', size) : NULL;
    }
    c->glyph = raster;
    c->glyph.alpha = NULL;
    if (raster.width && raster.height)
    {
        c->glyph.alpha = malloc((size_t)raster.width * (size_t)raster.height);
        if (!c->glyph.alpha)
            return NULL;
        for (int y = 0; y < raster.height; y++)
            memcpy(c->glyph.alpha + y * raster.width, scratch + y * FONT_GLYPH_SIDE, (size_t)raster.width);
    }
    c->code = code;
    c->size = size;
    c->valid = 1;
    return &c->glyph;
}

unsigned font_next(const char **text)
{
    const unsigned char *s = (const unsigned char *)*text;
    unsigned c = s[0];
    int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (extra)
        c &= 0x3fu >> extra;
    s++;
    for (int i = 0; i < extra && (*s & 0xc0) == 0x80; i++)
        c = c << 6 | (*s++ & 0x3fu);
    *text = (const char *)s;
    return c;
}
