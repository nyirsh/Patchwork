// The font backend on a Mac, for host/preview.c: CoreText's Helvetica Neue in place of the PS3's
// system font (SCE-PS3 Rodin), at the same pixel sizes (the em in pixels, as cellFontSetScalePixel
// takes it). vitals' host/font_host.c, with the advance kept in fractions
#include "font.h"

#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <math.h>
#include <string.h>

static CTFontRef fonts[FONT_MAX_SIZE + 1];

int font_backend_init(void)
{
    return 0;
}

void font_backend_close(void)
{
    for (unsigned i = 0; i <= FONT_MAX_SIZE; ++i)
        if (fonts[i] != NULL)
        {
            CFRelease(fonts[i]);
            fonts[i] = NULL;
        }
}

int font_backend_raster(unsigned code, unsigned size, FontGlyph *g)
{
    uint8_t *alpha = g->alpha;
    memset(g, 0, sizeof(*g));
    g->alpha = alpha;
    if (size > FONT_MAX_SIZE || code > 0xffff)
        return -1;
    if (fonts[size] == NULL)
        fonts[size] = CTFontCreateWithName(CFSTR("Helvetica Neue"), (CGFloat)size, NULL);
    CTFontRef font = fonts[size];
    UniChar character = (UniChar)code;
    CGGlyph glyph;
    if (font == NULL || !CTFontGetGlyphsForCharacters(font, &character, &glyph, 1))
        return -1;
    CGSize advance;
    CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, &glyph, &advance, 1);
    CGRect box = CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationHorizontal, &glyph, NULL, 1);
    g->advance = (float)advance.width;
    if (box.size.width <= 0 || box.size.height <= 0)
        return 0;
    g->left = (int)floor(box.origin.x) - 1;
    g->top = (int)ceil(box.origin.y + box.size.height) + 1;
    g->width = (int)ceil(box.origin.x + box.size.width) + 1 - g->left;
    g->height = g->top - ((int)floor(box.origin.y) - 1);
    if (g->width > FONT_GLYPH_SIDE || g->height > FONT_GLYPH_SIDE)
        return -1;
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGContextRef context =
        CGBitmapContextCreate(g->alpha, FONT_GLYPH_SIDE, FONT_GLYPH_SIDE, 8, FONT_GLYPH_SIDE, gray, kCGImageAlphaNone);
    CGColorSpaceRelease(gray);
    if (context == NULL)
        return -1;
    CGContextSetGrayFillColor(context, 1.0, 1.0);
    CGContextSetShouldAntialias(context, true);
    // Row 0 of the buffer is the top: the baseline is top rows down from it
    CGPoint origin = {(CGFloat)-g->left, (CGFloat)(FONT_GLYPH_SIDE - g->top)};
    CTFontDrawGlyphs(font, &glyph, &origin, 1, context);
    CGContextRelease(context);
    return 0;
}
