// Text in the system font, into a canvas of 0xAARRGGBB pixels: each glyph rasterised by the console's
// backend at the size it's drawn (font_ps3.c with cellFont, host/font_host.c with CoreText), so text
// is sharp at every resolution, and kept in a cache. After vitals' app (shared/app/font.c)
#ifndef PATCHWORK_APP_FONT_H
#define PATCHWORK_APP_FONT_H

#include <stdint.h>

// The largest glyph image, either way: text up to about 70 pixels (the 32-pixel title at 1080)
#define FONT_GLYPH_SIDE 112
#define FONT_MIN_SIZE 6
#define FONT_MAX_SIZE 80

typedef struct
{
    // Coverage, FONT_GLYPH_SIDE a row (backends) or width a row (the cache)
    uint8_t *alpha;
    // The image's size, where it sits from the pen (left) and above the baseline (top)
    int width, height, left, top;
    // How far the pen moves, in pixels
    float advance;
} FontGlyph;

// The backend: 0, or a negative error
int font_backend_init(void);
void font_backend_close(void);
// One character at size pixels (the em), its coverage into glyph->alpha (FONT_GLYPH_SIDE bytes a row,
// FONT_GLYPH_SIDE rows, given): 0, or -1 when it has none
int font_backend_raster(unsigned code, unsigned size, FontGlyph *glyph);

int font_init(void);
void font_close(void);

// The glyph of code at size, rasterised the first time; NULL when there's none
const FontGlyph *font_glyph(unsigned code, unsigned size);
// The next character of UTF-8 text, and where the one after it starts
unsigned font_next(const char **text);

#endif
