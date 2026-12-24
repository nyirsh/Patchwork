// The Vita app's screens (Patchwork-Vita/app/src/ui.c), drawn the same, into the PS3's canvas.
//
// Everything is placed in the Vita's 960x544 layout and turned into canvas pixels as it's drawn, the
// way vitals' app scales its layout to the screen (shared/app/ui.c's S()): text is rasterised at its
// size on the canvas, and shapes are drawn there, so both stay sharp at 1080 instead of being stretched
// after. Unlike vitals, the layout is fitted into the TV's safe area (ui_canvas), and the background
// and the footer's bar reach the screen's edges around it.
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "font.h"

#define WIDTH UI_LAYOUT_WIDTH
#define HEIGHT UI_LAYOUT_HEIGHT
// The footer top, and how far the menu may reach above it
#define FOOTER_TOP 509
#define MENU_BOTTOM 500

// What the layout draws, which goes inside the safe area: the cards' left and right edges, the
// header's top and the footer's controls' bottom
#define CONTENT_LEFT 28
#define CONTENT_RIGHT 932
#define CONTENT_TOP 12
#define CONTENT_BOTTOM 540

// 0xAARRGGBB, alpha ignored
#define RGB(r, g, b) (0xff000000u | ((unsigned)(r) << 16) | ((unsigned)(g) << 8) | (unsigned)(b))

// Refresh palette, the Vita app's
static const uint32_t bg = RGB(22, 13, 29), panel = RGB(37, 26, 50), white = RGB(245, 241, 250),
                      muted = RGB(180, 168, 198), green = RGB(128, 209, 46), red = RGB(255, 115, 125),
                      blue = RGB(120, 155, 255), orange = RGB(255, 173, 80), highlight = RGB(56, 40, 76),
                      dim_blue = RGB(92, 116, 196), faded = RGB(132, 118, 150);
// The popup's shade over the screen: bg at 176/255
#define SHADE_ALPHA 176

static uint32_t *canvas;
static int canvas_w = 1280, canvas_h = 720;
// Layout to canvas: x * scale + offset_x
static float scale = 1.0f, offset_x, offset_y;
static int circle_confirms;

void ui_canvas(int width, int height)
{
    canvas_w = width;
    canvas_h = height;
    // The safe area's size, and the largest scale that fits the layout's content in it either way
    float safe_w = (float)width * (100 - 2 * UI_SAFE_MARGIN_PERCENT) / 100.0f;
    float safe_h = (float)height * (100 - 2 * UI_SAFE_MARGIN_PERCENT) / 100.0f;
    float across = safe_w / (CONTENT_RIGHT - CONTENT_LEFT), down = safe_h / (CONTENT_BOTTOM - CONTENT_TOP);
    scale = across < down ? across : down;
    // Across, the content's middle on the canvas's. Down, its bottom on the safe area's: on a 16:9
    // canvas the content fills the safe area's height anyway, and on a 4:3 one (taller than the layout)
    // the room left goes above the header, so the footer's bar keeps its height under the controls
    offset_x = (float)width / 2.0f - (CONTENT_LEFT + CONTENT_RIGHT) / 2.0f * scale;
    offset_y = (float)height - (float)height * UI_SAFE_MARGIN_PERCENT / 100.0f - CONTENT_BOTTOM * scale;
}

void ui_transform(float *s, float *x, float *y)
{
    *s = scale;
    *x = offset_x;
    *y = offset_y;
}

void ui_set_circle_confirms(int circle)
{
    circle_confirms = circle;
}

// Layout to canvas pixels, rounded: shapes side by side still meet
static int CX(float x)
{
    return (int)floorf(offset_x + x * scale + 0.5f);
}

static int CY(float y)
{
    return (int)floorf(offset_y + y * scale + 0.5f);
}

static uint32_t tone(UiTone t, uint32_t usual)
{
    switch (t)
    {
    case UI_TONE_GREEN:
        return green;
    case UI_TONE_ORANGE:
        return orange;
    case UI_TONE_RED:
        return red;
    case UI_TONE_FADED:
        return faded;
    default:
        return usual;
    }
}

// Canvas pixels [x0, x1) x [y0, y1) in c
static void fill(int x0, int y0, int x1, int y1, uint32_t c)
{
    x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > canvas_w ? canvas_w : x1, y1 = y1 > canvas_h ? canvas_h : y1;
    for (int y = y0; y < y1; y++)
    {
        uint32_t *row = canvas + (size_t)y * (size_t)canvas_w;
        for (int x = x0; x < x1; x++)
            row[x] = c;
    }
}

// c over the canvas pixel at (x, y) by coverage, 0 (none) to 255 (all of it)
static void blend(int x, int y, uint32_t c, unsigned coverage)
{
    if (x < 0 || y < 0 || x >= canvas_w || y >= canvas_h || coverage == 0)
        return;
    uint32_t *at = canvas + (size_t)y * (size_t)canvas_w + x;
    if (coverage >= 255)
    {
        *at = c;
        return;
    }
    uint32_t under = *at, out = 0xff000000u;
    for (unsigned shift = 0; shift < 24; shift += 8)
    {
        uint32_t a = (under >> shift) & 255, b = (c >> shift) & 255;
        out |= ((a * (255 - coverage) + b * coverage + 127) / 255) << shift;
    }
    *at = out;
}

static void rect(float x, float y, float w, float h, uint32_t c)
{
    fill(CX(x), CY(y), CX(x + w), CY(y + h), c);
}

// How much of the canvas pixel (px, py) the disc at (cx, cy) of radius r (canvas pixels) covers: 4x4
// samples, 0 to 255
static unsigned disc_coverage(int px, int py, float cx, float cy, float r)
{
    unsigned inside = 0;
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++)
        {
            float dx = (float)px + (i + 0.5f) / 4.0f - cx, dy = (float)py + (j + 0.5f) / 4.0f - cy;
            inside += dx * dx + dy * dy <= r * r;
        }
    return inside * 255 / 16;
}

// A filled circle at (x, y), radius r, in layout units
static void disc(float x, float y, float r, uint32_t c)
{
    float cx = offset_x + x * scale, cy = offset_y + y * scale, cr = r * scale;
    for (int py = (int)floorf(cy - cr); py <= (int)ceilf(cy + cr); py++)
        for (int px = (int)floorf(cx - cr); px <= (int)ceilf(cx + cr); px++)
            blend(px, py, c, disc_coverage(px, py, cx, cy, cr));
}

// A card with rounded corners, smoothed: each corner pixel blended by how much the curve covers it
static void card(float x, float y, float w, float h, uint32_t c)
{
    int x0 = CX(x), y0 = CY(y), x1 = CX(x + w), y1 = CY(y + h);
    int r = (int)floorf(10.0f * scale + 0.5f);
    fill(x0 + r, y0, x1 - r, y1, c);
    fill(x0, y0 + r, x0 + r, y1 - r, c);
    fill(x1 - r, y0 + r, x1, y1 - r, c);
    for (int dy = 0; dy < r; dy++)
        for (int dx = 0; dx < r; dx++)
        {
            unsigned coverage = disc_coverage(dx, dy, (float)r, (float)r, (float)r);
            blend(x0 + dx, y0 + dy, c, coverage);
            blend(x1 - 1 - dx, y0 + dy, c, coverage);
            blend(x0 + dx, y1 - 1 - dy, c, coverage);
            blend(x1 - 1 - dx, y1 - 1 - dy, c, coverage);
        }
}

// ---- Text ----

static unsigned font_size(float px)
{
    return (unsigned)floorf(px * scale + 0.5f);
}

// Draws text with its baseline at y, if draw; returns its width, in layout units
static float run_text(float x, float y, const char *s, uint32_t c, float px, int draw)
{
    unsigned size = font_size(px);
    float start = offset_x + x * scale, pen = start;
    int baseline = CY(y);
    while (*s)
    {
        const FontGlyph *g = font_glyph(font_next(&s), size);
        if (!g)
            continue;
        if (draw && g->alpha)
        {
            int left = (int)floorf(pen + 0.5f) + g->left, top = baseline - g->top;
            for (int gy = 0; gy < g->height; gy++)
                for (int gx = 0; gx < g->width; gx++)
                    blend(left + gx, top + gy, c, g->alpha[gy * g->width + gx]);
        }
        pen += g->advance;
    }
    return (pen - start) / scale;
}

// The box the text's drawn pixels fill, from a pen at 0 on a baseline at 0, in layout units: x from
// left to right, y from top to bottom (negative above the baseline)
static void ink(const char *s, float px, float *left, float *top, float *right, float *bottom)
{
    unsigned size = font_size(px);
    float pen = 0;
    int l = 1 << 20, t = 1 << 20, r = -(1 << 20), b = -(1 << 20);
    while (*s)
    {
        const FontGlyph *g = font_glyph(font_next(&s), size);
        if (!g)
            continue;
        if (g->width > 0 && g->height > 0)
        {
            int x0 = (int)floorf(pen + 0.5f) + g->left, y0 = -g->top;
            l = x0 < l ? x0 : l;
            t = y0 < t ? y0 : t;
            r = x0 + g->width > r ? x0 + g->width : r;
            b = y0 + g->height > b ? y0 + g->height : b;
        }
        pen += g->advance;
    }
    if (l > r)
        l = t = r = b = 0;
    *left = (float)l / scale;
    *top = (float)t / scale;
    *right = (float)r / scale;
    *bottom = (float)b / scale;
}

static float width(const char *s, float px)
{
    return run_text(0, 0, s, 0, px, 0);
}

// Text whose baseline is at y
static void text_on(float x, float y, const char *s, uint32_t c, float px)
{
    run_text(x, y, s, c, px, 1);
}

// Text with its top at y (its capitals start about a fifth of px lower), size px
static void text(float x, float y, const char *s, uint32_t c, float px)
{
    text_on(x, y + px * 9 / 10, s, c, px);
}

// Text cut short with "..." so it ends before right
static void text_fit(float x, float y, const char *s, uint32_t c, float px, float right)
{
    if (x + width(s, px) <= right)
    {
        text(x, y, s, c, px);
        return;
    }
    char cut[256];
    size_t n = strlen(s);
    if (n >= sizeof(cut) - 4)
        n = sizeof(cut) - 4;
    while (n > 0)
    {
        // Never inside a character
        while (n > 0 && ((unsigned char)s[n] & 0xc0) == 0x80)
            n--;
        memcpy(cut, s, n);
        memcpy(cut + n, "...", 4);
        if (x + width(cut, px) <= right)
            break;
        n--;
    }
    text(x, y, cut, c, px);
}

// ---- The controls' symbols ----

#define GLYPH 16
#define START_HEIGHT 18
#define CHEVRON_W 18
#define CHEVRON_H 11
#define START_TEXT 12

#define LABEL_SIZE 16
#define FOOTER_HEIGHT (HEIGHT - FOOTER_TOP)

typedef enum
{
    SHAPE_CROSS,
    SHAPE_CIRCLE,
    SHAPE_TRIANGLE,
    SHAPE_SQUARE,
    SHAPE_DPAD,
    SHAPE_START,
    SHAPE_SELECT,
    SHAPE_UP,
    SHAPE_DOWN,
} Shape;

// The START and SELECT key caps' widths: their words, and room either side
static float start_width, select_width;

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

// How far (x, y) is from the segment a-b
static float segment(float x, float y, float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay;
    float t = clampf(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
    float px = ax + t * dx - x, py = ay + t * dy - y;
    return sqrtf(px * px + py * py);
}

static float minf(float a, float b)
{
    return a < b ? a : b;
}

// A rounded rectangle [0, w) x [0, h) with corners of radius r: how far outside it (x, y) is
static float rounded_box(float x, float y, float w, float h, float r)
{
    float cx = clampf(x, r, w - r), cy = clampf(y, r, h - r);
    return sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy)) - r;
}

// The Vita app's shapes, as distances in layout units: inside where it's 0 or less
static float distance(Shape shape, float x, float y, float w)
{
    const float c = GLYPH / 2.0f, line = 1.35f;
    switch (shape)
    {
    case SHAPE_CROSS:
        return minf(segment(x, y, 3.0f, 3.0f, 13.0f, 13.0f), segment(x, y, 13.0f, 3.0f, 3.0f, 13.0f)) - line - 0.15f;
    case SHAPE_CIRCLE:
        return fabsf(sqrtf((x - c) * (x - c) + (y - c) * (y - c)) - 5.9f) - line;
    case SHAPE_TRIANGLE:
    {
        const float top = 2.2f, bottom = 13.2f, left = 1.8f, right = 14.2f;
        return minf(minf(segment(x, y, c, top, left, bottom), segment(x, y, c, top, right, bottom)),
                    segment(x, y, left, bottom, right, bottom)) -
               line;
    }
    case SHAPE_SQUARE:
    {
        float d = fmaxf(fabsf(x - c), fabsf(y - c)) - 5.6f;
        return fabsf(d) - line;
    }
    case SHAPE_DPAD:
    {
        float bar = 2.3f, reach = 7.6f;
        float across = fmaxf(fabsf(x - c) - reach, fabsf(y - c) - bar);
        float down = fmaxf(fabsf(x - c) - bar, fabsf(y - c) - reach);
        return minf(across, down);
    }
    case SHAPE_START:
    case SHAPE_SELECT:
        return rounded_box(x, y, w, START_HEIGHT, 4.5f);
    case SHAPE_UP:
    case SHAPE_DOWN:
    {
        float tip = shape == SHAPE_UP ? 2.0f : CHEVRON_H - 2.0f, ends = shape == SHAPE_UP ? CHEVRON_H - 2.0f : 2.0f;
        return minf(segment(x, y, 2.0f, ends, CHEVRON_W / 2.0f, tip),
                    segment(x, y, CHEVRON_W - 2.0f, ends, CHEVRON_W / 2.0f, tip)) -
               1.5f;
    }
    default:
        return 1.0f;
    }
}

// A shape w x h (layout units) at x, y, in c: each canvas pixel it covers sampled 4x4 in the layout,
// so it's drawn at the canvas's resolution
static void shape_at(Shape shape, float x, float y, float w, float h, uint32_t c)
{
    int x0 = CX(x), y0 = CY(y), x1 = CX(x + w), y1 = CY(y + h);
    float origin_x = offset_x + x * scale, origin_y = offset_y + y * scale;
    for (int py = y0; py < y1; py++)
        for (int px = x0; px < x1; px++)
        {
            unsigned inside = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++)
                    inside += distance(shape, ((float)px + (sx + 0.5f) / 4.0f - origin_x) / scale,
                                       ((float)py + (sy + 0.5f) / 4.0f - origin_y) / scale, w) <= 0.0f;
            blend(px, py, c, inside * 255 / 16);
        }
}

static float glyph_width(UiGlyph g)
{
    return g == UI_GLYPH_START ? start_width + 7 : g == UI_GLYPH_SELECT ? select_width + 7 : GLYPH + 6;
}

// A symbol at x, y: a 16-unit square, or the START or SELECT key cap, which is 18 tall and starts one
// higher. Confirm and Back follow the console's setting (Circle confirms on Japanese consoles)
static void glyph(float x, float y, UiGlyph g)
{
    Shape shape;
    switch (g)
    {
    case UI_GLYPH_CONFIRM:
        shape = circle_confirms ? SHAPE_CIRCLE : SHAPE_CROSS;
        break;
    case UI_GLYPH_BACK:
        shape = circle_confirms ? SHAPE_CROSS : SHAPE_CIRCLE;
        break;
    case UI_GLYPH_TRIANGLE:
        shape = SHAPE_TRIANGLE;
        break;
    case UI_GLYPH_SQUARE:
        shape = SHAPE_SQUARE;
        break;
    case UI_GLYPH_DPAD:
        shape = SHAPE_DPAD;
        break;
    case UI_GLYPH_START:
        shape = SHAPE_START;
        break;
    case UI_GLYPH_SELECT:
        shape = SHAPE_SELECT;
        break;
    default:
        return;
    }
    if (shape == SHAPE_START || shape == SHAPE_SELECT)
    {
        const char *word = shape == SHAPE_START ? "START" : "SELECT";
        float cap_width = shape == SHAPE_START ? start_width : select_width;
        shape_at(shape, x, y - 1, cap_width, START_HEIGHT, white);
        // The word on the cap, its drawn pixels in the cap's middle
        float left, top, right, bottom;
        ink(word, START_TEXT, &left, &top, &right, &bottom);
        float pen = x + (cap_width - (right - left)) / 2 - left;
        float baseline = y - 1 + (START_HEIGHT - (bottom - top)) / 2 - top;
        text_on(pen, baseline, word, panel, START_TEXT);
        return;
    }
    shape_at(shape, x, y, GLYPH, GLYPH, white);
}

// The controls in a strip from top, height tall: symbols and words centred on its middle line
static void hints(float x, float top, float height, const UiHint *list, unsigned count)
{
    const float middle2 = 2 * top + height;
    // The words' capitals centred: they're about 0.72 of the size tall, and drawn from the baseline
    const float baseline = (middle2 + LABEL_SIZE * 72 / 100.0f + 1) / 2;
    for (unsigned i = 0; i < count; i++)
    {
        if (list[i].glyph != UI_GLYPH_NONE)
        {
            glyph(x, (middle2 - GLYPH) / 2, list[i].glyph);
            x += glyph_width(list[i].glyph);
        }
        text_on(x, baseline, list[i].label, white, LABEL_SIZE);
        x += width(list[i].label, LABEL_SIZE) + 30;
    }
}

int ui_init(void)
{
    ui_canvas(canvas_w, canvas_h);
    return 0;
}

static void header(void)
{
    text(28, 17, "Patchwork", white, 32);
    float left = 28 + width("Patchwork", 32) + 10;
    text(left, 31, "for LittleBigPlanet on PS3", muted, 17);
    text(30, 58, "Version " PATCHWORK_APP_VERSION, faded, 15);
}

#define CARD_HEIGHT 54
#define CARD_STEP 60
#define HEADING_STEP 32

static int item_step(const UiItem *item)
{
    return item->heading ? HEADING_STEP : CARD_STEP;
}

// How tall items first to last are on screen, the last one's gap aside
static int span(const UiItem *items, unsigned first, unsigned last)
{
    int h = 0;
    for (unsigned i = first; i <= last; i++)
        h += item_step(&items[i]);
    return h - (items[last].heading ? 0 : CARD_STEP - CARD_HEIGHT);
}

// The menu's cards from top down, scrolled so the selected one shows
static void menu(const UiItem *items, unsigned count, unsigned selected, int top)
{
    if (!count)
        return;
    const int room = MENU_BOTTOM - top;
    unsigned first = 0;
    // Down as far as the selected one needs, and the one after it when there's one
    unsigned want = selected + 1 < count ? selected + 1 : selected;
    while (first < selected && span(items, first, want) > room)
        first++;
    // A heading stays with the items under it
    if (first > 0 && items[first - 1].heading && span(items, first - 1, want) <= room)
        first--;

    int y = top;
    unsigned i = first;
    for (; i < count && y + (items[i].heading ? HEADING_STEP : CARD_HEIGHT) <= MENU_BOTTOM; y += item_step(&items[i]), i++)
    {
        const UiItem *item = &items[i];
        if (item->heading)
        {
            text(32, y + 10, item->label, muted, 16);
            float w = width(item->label, 16);
            rect(32 + w + 14, y + 19, 900 - w - 18, 1, highlight);
            continue;
        }
        int on = i == selected;
        card(28, y, 904, CARD_HEIGHT, on ? highlight : panel);
        if (on)
            rect(28, y + 12, 4, CARD_HEIGHT - 24, blue);
        const float label_y = y + 5;
        text(48, label_y, item->label, on ? white : muted, 20);
        float x = 48 + width(item->label, 20) + 16;
        if (item->choice)
        {
            uint32_t arrows = on ? blue : dim_blue;
            if (!item->choice_first)
                text(x, label_y + 2, "<", arrows, 16);
            x += width("<  ", 16);
            text(x, label_y, item->choice, tone(item->choice_tone, arrows), 20);
            x += width(item->choice, 20);
            if (!item->choice_last)
                text(x + width("  ", 16), label_y + 2, ">", arrows, 16);
        }
        else if (item->value)
            text_fit(x, label_y + 3, item->value, on ? blue : dim_blue, 17, 912);
        if (item->description)
            text_fit(48, y + 30, item->description, tone(item->description_tone, faded), 15, 912);
    }
    // Where the list goes on out of sight: chevrons in the margin right of the cards, at its ends
    const float mark_x = 932 + (WIDTH - 932 - CHEVRON_W) / 2.0f;
    if (first > 0)
        shape_at(SHAPE_UP, mark_x, (float)top + 4, CHEVRON_W, CHEVRON_H, blue);
    if (i < count)
        shape_at(SHAPE_DOWN, mark_x, (float)(y - (CARD_STEP - CARD_HEIGHT)) - CHEVRON_H - 4, CHEVRON_W, CHEVRON_H,
                 blue);
}

// The popup's text from y, in a column w wide at x: broken into lines at spaces, a line starting "- "
// a bullet (its wrapped lines indented under its words), an empty line a half-line gap. Drawn if
// draw; returns how tall it is
static int popup_text(const char *at, float x, int y, float w, int draw)
{
    const int line_height = 24, bullet_indent = 18;
    int line_y = y;
    int indent = 0;
    while (*at)
    {
        if (*at == '\n')
        {
            line_y += line_height / 2;
            at++;
            indent = 0;
            continue;
        }
        if (at[0] == '-' && at[1] == ' ')
        {
            if (draw)
                disc(x + 6, (float)line_y + 16 * 9 / 10.0f - 5, 2.5f, muted);
            indent = bullet_indent;
            at += 2;
        }
        char line[200];
        size_t n = 0, fits = 0;
        while (at[n] && at[n] != '\n' && n < sizeof(line) - 1)
        {
            line[n] = at[n];
            line[n + 1] = '\0';
            if (width(line, 16) > w - indent)
                break;
            n++;
            if (!at[n] || at[n] == ' ' || at[n] == '\n')
                fits = n;
        }
        if (!fits)
        {
            // A word longer than the line (a URL): cut where it fills it, between characters
            fits = n ? n : 1;
            while (fits > 1 && ((unsigned char)at[fits] & 0xc0) == 0x80)
                fits--;
        }
        memcpy(line, at, fits);
        line[fits] = '\0';
        if (draw)
            text(x + indent, line_y, line, muted, 16);
        at += fits;
        while (*at == ' ')
            at++;
        if (*at == '\n')
        {
            at++;
            indent = 0;
        }
        line_y += line_height;
    }
    return line_y - y;
}

// The screen darkened under the popup: every pixel, the safe area's margins too
static void shade(void)
{
    size_t count = (size_t)canvas_w * (size_t)canvas_h;
    const uint32_t keep = 255 - SHADE_ALPHA;
    const uint32_t over_rb = (bg & 0xff00ffu) * SHADE_ALPHA, over_g = (bg & 0x00ff00u) * SHADE_ALPHA;
    for (size_t i = 0; i < count; i++)
    {
        uint32_t p = canvas[i];
        uint32_t rb = (((p & 0xff00ffu) * keep + over_rb) >> 8) & 0xff00ffu;
        uint32_t g = (((p & 0x00ff00u) * keep + over_g) >> 8) & 0x00ff00u;
        canvas[i] = 0xff000000u | rb | g;
    }
}

static void popup(const UiScreen *s)
{
    shade();
    const char *body = s->popup_text ? s->popup_text : "";
    const int w = 640, x = (WIDTH - w) / 2;
    // As tall as its text, between the title and the buttons
    int h = 62 + popup_text(body, 0, 0, w - 56, 0) + 50;
    if (h < 190)
        h = 190;
    if (h > FOOTER_TOP - 20)
        h = FOOTER_TOP - 20;
    const int y = (HEIGHT - h) / 2 - 20 < 10 ? 10 : (HEIGHT - h) / 2 - 20;
    card(x, y, w, h, panel);
    text_fit(x + 28, y + 22, s->popup_title, white, 22, x + w - 28);
    popup_text(body, x + 28, y + 62, w - 56, 1);
    hints(x + 28, y + h - 44, FOOTER_HEIGHT, s->popup_hints, s->popup_hint_count);
}

void ui_draw(uint32_t *pixels, const UiScreen *s)
{
    canvas = pixels;
    start_width = width("START", START_TEXT) + 12;
    select_width = width("SELECT", START_TEXT) + 12;
    fill(0, 0, canvas_w, canvas_h, bg);
    header();
    int y = 92;
    if (s->title)
    {
        text(28, y, s->title, white, 22);
        if (s->note)
        {
            // Right-aligned: the words, the symbol and the words after it
            const char *after = s->note_after ? s->note_after : "";
            float symbol = s->note_glyph != UI_GLYPH_NONE ? glyph_width(s->note_glyph) + 4 : 0;
            float x = 932 - width(s->note, 15) - symbol - width(after, 15);
            uint32_t c = tone(s->note_tone, muted);
            text(x, y + 6, s->note, c, 15);
            x += width(s->note, 15);
            if (symbol)
            {
                // The symbol's middle on the words' capitals: they're about 0.72 of the size tall
                glyph(x + 4, y + 6 + 15 * 9 / 10.0f - 15 * 36 / 100.0f - GLYPH / 2.0f, s->note_glyph);
                x += symbol;
            }
            text(x, y + 6, after, c, 15);
        }
        y += 36;
    }
    if (s->warning_title)
    {
        card(28, y, 904, 58, panel);
        rect(28, y + 12, 4, 34, orange);
        text(48, y + 6, s->warning_title, orange, 19);
        text_fit(48, y + 32, s->warning_text ? s->warning_text : "", muted, 15, 912);
        y += 68;
    }
    menu(s->items, s->count, s->selected, y);
    // The footer's bar, to the screen's edges below and either side
    fill(0, CY(FOOTER_TOP), canvas_w, canvas_h, panel);
    hints(28, FOOTER_TOP, FOOTER_HEIGHT, s->hints, s->hint_count);
    if (s->popup_title)
        popup(s);
}
