// The app's screens, drawn as the Vita app draws them (Patchwork-Vita/app/src/ui.c), in its 960x544
// layout, into a canvas of the PS3's: the layout is scaled to the canvas and set inside the TV's safe
// area (ui_canvas). Plain C over a pixel buffer and the font (font.h), so host/preview.c draws the same
// screens on a computer
#ifndef PATCHWORK_APP_UI_H
#define PATCHWORK_APP_UI_H

#include <stdint.h>

typedef enum
{
    UI_TONE_USUAL,
    UI_TONE_GREEN,
    UI_TONE_ORANGE,
    UI_TONE_RED,
    UI_TONE_FADED,
} UiTone;

typedef struct
{
    const char *label;
    // Under the label, small; NULL for none
    const char *description;
    UiTone description_tone;
    // What Left and Right choose ("On"), between arrows after the label; NULL for none
    const char *choice;
    UiTone choice_tone;
    int choice_first, choice_last;
    // A value shown after the label instead (a join key); NULL for none
    const char *value;
    // A heading over the items after it: label alone, small, never selected
    int heading;
} UiItem;

typedef enum
{
    UI_GLYPH_NONE,
    UI_GLYPH_CONFIRM,
    UI_GLYPH_BACK,
    UI_GLYPH_TRIANGLE,
    UI_GLYPH_SQUARE,
    UI_GLYPH_DPAD,
    UI_GLYPH_START,
    UI_GLYPH_SELECT,
} UiGlyph;

typedef struct
{
    UiGlyph glyph;
    const char *label;
} UiHint;

typedef struct
{
    // The screen's title under the header, and a note at its right; NULL for none. A note may have a
    // control's symbol in it, between note and note_after, and a colour (a warning's orange)
    const char *title, *note;
    UiGlyph note_glyph;
    const char *note_after;
    UiTone note_tone;
    // A warning card above the menu; NULL for none
    const char *warning_title, *warning_text;
    const UiItem *items;
    unsigned count, selected;
    const UiHint *hints;
    unsigned hint_count;
    // A message card over everything (a question, or what just happened); NULL for none
    const char *popup_title, *popup_text;
    const UiHint *popup_hints;
    unsigned popup_hint_count;
} UiScreen;

// The layout's size, the Vita's screen
#define UI_LAYOUT_WIDTH 960
#define UI_LAYOUT_HEIGHT 544
// How much of the canvas's each side is left out of the TV's safe area: what an overscanning TV may
// cut, 5% (title safe, 90% of the picture). Only the background and the footer's bar go into it
#define UI_SAFE_MARGIN_PERCENT 5

// The font (font_init) must be up first: 0, or a negative error
int ui_init(void);
// The canvas the screens are drawn in: width x height pixels (0xAARRGGBB, a row after the other), shown
// on a screen with that shape (a 4:3 TV gets a 4:3 canvas)
void ui_canvas(int width, int height);
void ui_set_circle_confirms(int circle_confirms);
// The screen into pixels, the canvas's size
void ui_draw(uint32_t *pixels, const UiScreen *screen);

// The layout's scale on the canvas and where its 0,0 lands, in canvas pixels (for the preview's notes)
void ui_transform(float *scale, float *x, float *y);

#endif
