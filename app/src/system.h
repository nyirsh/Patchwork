// What the app asks of the console: files, the games installed, the plugin, the keyboard and HTTP.
// system_ps3.c on the PS3; host/system_host.c in a folder on a computer, for the preview
#ifndef PATCHWORK_APP_SYSTEM_H
#define PATCHWORK_APP_SYSTEM_H

#include <stddef.h>

#include "model.h"

// The saved servers: beside the plugin's config, so they stay when the app is deleted
#define PW_SERVERS_FILE PW_CONFIG_DIR "/servers.toml"
// The plugin the app carries, in its own folder (the .pkg's USRDIR)
#define PW_APP_DIR "/dev_hdd0/game/" PATCHWORK_APP_TITLE_ID "/USRDIR"
#define PW_BUNDLED_PLUGIN PW_APP_DIR "/patchwork.sprx"

// The whole file, NUL-terminated, in a new buffer (free it): NULL when it can't be read
char *sys_read(const char *path, size_t *size);
// The file made to hold data alone, its folders made first: 0, or a negative error
int sys_write(const char *path, const void *data, size_t size);
int sys_exists(const char *path);

// A game's EBOOT on /dev_hdd0 (a digital game's, or a disc game's update's), as the app finds it
typedef enum
{
    // None there: the disc's own runs, and a disc can't be changed
    SYS_EBOOT_NONE,
    // The game's own
    SYS_EBOOT_ORIGINAL,
    // The one this app patched (EBOOT.BIN.PATCHWORK says so), with the game's own in EBOOT.BIN.ORIG
    SYS_EBOOT_PATCHED,
    // EBOOT.BIN.ORIG there, but EBOOT.BIN isn't the app's: replaced by an update since it was patched, or
    // patched by Refresher. Patching again takes the one there as the game's own
    SYS_EBOOT_REPLACED,
} SysEboot;

typedef struct
{
    const PwTitle *title;
    SysEboot eboot;
    // In /dev_hdd0/game (a digital game, or a disc game's update), or the disc in the drive
    int on_hdd, on_disc;
    // The version it runs as (APP_VER): its update's when it has one, else the disc's
    char version[16];
    // The folder on /dev_hdd0/game is an update (a disc game's): its EBOOT is the one that runs
    int updated;
} SysGame;

// The game's state on the PS3: 1 when it's there at all
int sys_game_read(const PwTitle *title, SysGame *game);
// Its EBOOT on /dev_hdd0, as sys_game_read sets it
SysEboot sys_eboot_state(const PwTitle *title);

typedef enum
{
    SYS_PLUGIN_MISSING,
    SYS_PLUGIN_CURRENT,
    // Another build than the one this app carries (an older or newer one: the signed .sprx doesn't say)
    SYS_PLUGIN_OTHER,
} SysPluginState;

// Whether /dev_hdd0/plugins/patchwork.sprx is the plugin this app carries, byte for byte
SysPluginState sys_plugin_state(void);
// This app's plugin copied to /dev_hdd0/plugins: 0, or a negative error
int sys_plugin_copy(void);

// Patches the game's EBOOT to load the plugin, on the PS3 itself: decrypted, hooked (SPRXPatcher's
// loader, as Refresher does), encrypted again as the game's own was (NPDRM with its content ID, a free
// licence), decrypted again as a check, then put in place with the game's own kept in EBOOT.BIN.ORIG.
// progress is told each step, to show. 0, or -1 with why not in error
int sys_eboot_patch(const SysGame *game, void (*progress)(const char *step), char *error, size_t error_size);
// The game's own EBOOT back from EBOOT.BIN.ORIG, when it's PATCHED. 0, or -1 with why not in error
int sys_eboot_restore(const SysGame *game, char *error, size_t error_size);

// The keyboard, for text: 1 with out set to what was typed (UTF-8), 0 when cancelled. While it's open,
// present() is called each frame to keep the screen under it shown
typedef enum
{
    SYS_KEYBOARD_TEXT,
    SYS_KEYBOARD_URL,
} SysKeyboard;
int sys_keyboard(const char *title, const char *initial, SysKeyboard kind, size_t max, char *out, size_t size,
                 void (*present)(void));
// Whether Circle confirms (the console's "Enter button" setting: Japanese consoles)
int sys_circle_confirms(void);
// Random bytes, for a lobby password
void sys_random(unsigned char *out, size_t size);

// Fetches url (http or https) into out, at most size - 1 bytes, ended with a 0; 0 on a 200 reply,
// otherwise -1 with what went wrong in error. It waits for the reply, up to about 10 seconds.
// The server's certificate isn't checked: the PS3's list of authorities is too old for most
// servers' (Let's Encrypt's) certificates
int sys_http_get(const char *url, char *out, size_t size, char *error, size_t error_size);

#endif
