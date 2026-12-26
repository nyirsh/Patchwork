// The screen, the pads and the system's events on the PS3 (platform_ps3.c)
#ifndef PATCHWORK_APP_PLATFORM_H
#define PATCHWORK_APP_PLATFORM_H

#include <stdint.h>

// The RSX and the TV, in the console's own video mode: 0, or a negative error
int platform_display_init(void);
void platform_display_close(void);
// The canvas the app draws in (0xAARRGGBB, canvas width a row), and its size: the screen's own at
// 720p and 1080, else 1280x720 (16:9) or 960x720 (a 4:3 TV), which the RSX scales to the screen
uint32_t *platform_canvas(void);
void platform_canvas_size(int *width, int *height);
// The canvas onto the screen, at the next vertical blank
void platform_present(void);
// The last frame flipped again, unchanged, at the next vertical blank; 0 while no flip has worked yet
int platform_show_again(void);

int platform_pad_init(void);
// The buttons down on every pad, as app.h's Key: Cross or Circle as Confirm, by circle_confirms; the
// left stick as the directions
unsigned platform_pad_read(int circle_confirms);

// The system's events read (call it every frame): 1 once the system asks the app to quit. While the
// system draws over the app (the PS button's menu, the keyboard), the last frame is shown again
int platform_exit_requested(void);
// A function told of every system event (the keyboard's), besides the platform's own
void platform_on_event(void (*listener)(uint64_t status, uint64_t parameter));

void platform_sleep_ms(unsigned ms);
uint64_t platform_now_ms(void);

#endif
