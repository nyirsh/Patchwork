// The app's screens and what the buttons do on them: the Vita app's (Patchwork-Vita/app/src/main.c),
// for the PS3 plugin's one config. No PS3 calls: the console's part is in system.h, and the platform
// (main.c, or host/preview.c) reads the pad and shows what app_build gives
#ifndef PATCHWORK_APP_APP_H
#define PATCHWORK_APP_APP_H

#include "ui.h"

typedef enum
{
    KEY_UP = 1,
    KEY_DOWN = 2,
    KEY_LEFT = 4,
    KEY_RIGHT = 8,
    KEY_CONFIRM = 16,
    KEY_BACK = 32,
    KEY_TRIANGLE = 64,
    KEY_SQUARE = 128,
    KEY_START = 256,
    KEY_SELECT = 512,
} Key;

// Reads the plugin's state, its config, the saved servers and the games
void app_load(void);
// The screen as it is now
const UiScreen *app_build(void);
// Keys just pressed (Key)
void app_input(unsigned keys);

// Given by the platform: the screen drawn and shown now (while the app waits for a server, or under
// the keyboard), and the buttons read again after the keyboard closes, so the one that closed it
// isn't taken as a press
void app_present(void);
void app_keys_resync(void);

#endif
