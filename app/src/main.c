// The Patchwork app on the PS3: the screen, the pads and the system's events (platform_ps3.c) around
// the app's screens (app.c), which are the Vita app's
#include <stdint.h>
#include <sys/process.h>

#include "app.h"
#include "font.h"
#include "platform.h"
#include "system.h"
#include "ui.h"

SYS_PROCESS_PARAM(1001, 0x100000);

static int circle_confirms;
// The keys down at the last read
static unsigned held;

void app_present(void)
{
    ui_draw(platform_canvas(), app_build());
    platform_present();
}

void app_keys_resync(void)
{
    held = platform_pad_read(circle_confirms);
}

// Keys just pressed, and the directions again while held (after 300 ms, every 80 ms), as the Vita app has them
static unsigned pressed_keys(void)
{
    static uint64_t repeat_at;
    unsigned keys = platform_pad_read(circle_confirms);
    unsigned pressed = keys & ~held;
    uint64_t now = platform_now_ms();
    const unsigned directions = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
    if (pressed & directions)
        repeat_at = now + 300;
    else if ((keys & directions) && now >= repeat_at)
    {
        pressed |= keys & directions;
        repeat_at = now + 80;
    }
    held = keys;
    return pressed;
}

int main(void)
{
    if (platform_display_init() < 0 || font_init() < 0 || ui_init() < 0)
        return 1;
    int width, height;
    platform_canvas_size(&width, &height);
    ui_canvas(width, height);
    platform_pad_init();
    circle_confirms = sys_circle_confirms();
    ui_set_circle_confirms(circle_confirms);
    app_load();

    // The screen is drawn again only when a key changed it: drawing it takes the PPU some milliseconds
    // at 1080, and the RSX shows the last one meanwhile
    int changed = 1;
    while (!platform_exit_requested())
    {
        unsigned keys = pressed_keys();
        if (keys)
        {
            app_input(keys);
            changed = 1;
        }
        if (changed)
        {
            app_present();
            changed = 0;
        }
        // Otherwise the last frame flipped again at each vertical blank, as a game does: one flipped
        // while the TV was still taking the video mode stayed black until something redrew it. Until a
        // flip has worked, drawn again
        else if (!platform_show_again())
        {
            app_present();
            platform_sleep_ms(16);
        }
    }
    font_close();
    platform_display_close();
    return 0;
}
