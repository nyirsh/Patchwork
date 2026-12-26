// system.h on a computer, for host/preview.c: the PS3's files under a folder (host_root), the keyboard
// and the network answering what the preview set
#include "system.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "host.h"

char host_root[512];
const char *host_typed;
const char *host_http_reply;
int host_circle_confirms;

static void real_path(const char *path, char *out, size_t size)
{
    snprintf(out, size, "%s%s", host_root, path);
}

char *sys_read(const char *path, size_t *size)
{
    char real[1024];
    real_path(path, real, sizeof(real));
    FILE *file = fopen(real, "rb");
    if (!file)
        return NULL;
    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    fseek(file, 0, SEEK_SET);
    char *data = length >= 0 ? malloc((size_t)length + 1) : NULL;
    if (data && fread(data, 1, (size_t)length, file) != (size_t)length)
    {
        free(data);
        data = NULL;
    }
    fclose(file);
    if (!data)
        return NULL;
    data[length] = '\0';
    if (size)
        *size = (size_t)length;
    return data;
}

void host_make_folders(const char *real)
{
    char folder[1024];
    for (const char *slash = strchr(real + 1, '/'); slash; slash = strchr(slash + 1, '/'))
    {
        snprintf(folder, sizeof(folder), "%.*s", (int)(slash - real), real);
        mkdir(folder, 0777);
    }
}

int sys_write(const char *path, const void *data, size_t size)
{
    char real[1024];
    real_path(path, real, sizeof(real));
    host_make_folders(real);
    FILE *file = fopen(real, "wb");
    if (!file)
        return -errno;
    size_t done = fwrite(data, 1, size, file);
    return fclose(file) == 0 && done == size ? 0 : -1;
}

int sys_exists(const char *path)
{
    char real[1024];
    struct stat status;
    real_path(path, real, sizeof(real));
    return stat(real, &status) == 0;
}

static int sfo_value(const char *path, const char *key, char *out, size_t size)
{
    size_t length;
    char *sfo = sys_read(path, &length);
    if (!sfo)
        return -1;
    int rc = pw_sfo_string((const unsigned char *)sfo, length, key, out, size);
    free(sfo);
    return rc;
}

// As system_ps3.c reads them
int sys_game_read(const PwTitle *title, SysGame *game)
{
    char path[128], category[8] = "", disc_id[16] = "";
    memset(game, 0, sizeof(*game));
    game->title = title;
    snprintf(path, sizeof(path), "/dev_hdd0/game/%s/PARAM.SFO", title->title_id);
    if (sfo_value(path, "APP_VER", game->version, sizeof(game->version)) == 0)
    {
        game->on_hdd = 1;
        sfo_value(path, "CATEGORY", category, sizeof(category));
        game->updated = strcmp(category, "GD") == 0;
    }
    if (sfo_value("/dev_bdvd/PS3_GAME/PARAM.SFO", "TITLE_ID", disc_id, sizeof(disc_id)) == 0 &&
        strcmp(disc_id, title->title_id) == 0)
    {
        game->on_disc = 1;
        if (!game->on_hdd)
            sfo_value("/dev_bdvd/PS3_GAME/PARAM.SFO", "APP_VER", game->version, sizeof(game->version));
    }
    game->eboot = game->on_hdd ? sys_eboot_state(title) : SYS_EBOOT_NONE;
    // A disc game's update shows with its disc out of the drive too
    return game->on_hdd || game->on_disc;
}

SysPluginState sys_plugin_state(void)
{
    size_t installed_size, bundled_size;
    char *installed = sys_read(PW_PLUGIN_PATH, &installed_size);
    if (!installed)
        return SYS_PLUGIN_MISSING;
    char *bundled = sys_read(PW_BUNDLED_PLUGIN, &bundled_size);
    int same = bundled && bundled_size == installed_size && memcmp(bundled, installed, installed_size) == 0;
    free(installed);
    free(bundled);
    return same ? SYS_PLUGIN_CURRENT : SYS_PLUGIN_OTHER;
}

int sys_plugin_copy(void)
{
    size_t size;
    char *plugin = sys_read(PW_BUNDLED_PLUGIN, &size);
    if (!plugin)
        return -1;
    int rc = sys_write(PW_PLUGIN_PATH, plugin, size);
    free(plugin);
    return rc;
}

int sys_keyboard(const char *title, const char *initial, SysKeyboard kind, size_t max, char *out, size_t size,
                 void (*present)(void))
{
    (void)title, (void)kind, (void)present;
    if (!host_typed)
        return 0;
    snprintf(out, size, "%.*s", (int)max, host_typed[0] == '+' ? initial : host_typed);
    if (host_typed[0] == '+')
        snprintf(out + strlen(out), size - strlen(out), "%s", host_typed + 1);
    return 1;
}

int sys_circle_confirms(void)
{
    return host_circle_confirms;
}

void sys_random(unsigned char *out, size_t size)
{
    for (size_t i = 0; i < size; i++)
        out[i] = (unsigned char)(i * 37 + 11);
}

int sys_http_get(const char *url, char *out, size_t size, char *error, size_t error_size)
{
    (void)url;
    if (!host_http_reply)
    {
        snprintf(error, error_size, "Couldn't connect (0x80710108).");
        return -1;
    }
    snprintf(out, size, "%s", host_http_reply);
    return 0;
}

// The EBOOT on a computer: no scetool, so patching copies the EBOOT aside and marks it, which is all
// the screens need
static void eboot_path(const PwTitle *title, const char *name, char *out, size_t size)
{
    char path[256];
    snprintf(path, sizeof(path), "/dev_hdd0/game/%s/USRDIR/%s", title->title_id, name);
    real_path(path, out, size);
}

static int host_exists(const char *real)
{
    struct stat status;
    return stat(real, &status) == 0;
}

SysEboot sys_eboot_state(const PwTitle *title)
{
    char eboot[1024], orig[1024], marker[1024];
    eboot_path(title, "EBOOT.BIN", eboot, sizeof(eboot));
    eboot_path(title, "EBOOT.BIN.ORIG", orig, sizeof(orig));
    eboot_path(title, "EBOOT.BIN.PATCHWORK", marker, sizeof(marker));
    if (!host_exists(eboot))
        return SYS_EBOOT_NONE;
    if (!host_exists(orig))
        return SYS_EBOOT_ORIGINAL;
    return host_exists(marker) ? SYS_EBOOT_PATCHED : SYS_EBOOT_REPLACED;
}

int sys_eboot_patch(const SysGame *game, void (*progress)(const char *step), char *error, size_t error_size)
{
    char eboot[1024], orig[1024], marker[1024];
    eboot_path(game->title, "EBOOT.BIN", eboot, sizeof(eboot));
    eboot_path(game->title, "EBOOT.BIN.ORIG", orig, sizeof(orig));
    eboot_path(game->title, "EBOOT.BIN.PATCHWORK", marker, sizeof(marker));
    progress("Decrypting the EBOOT...");
    if (rename(eboot, orig) != 0)
    {
        snprintf(error, error_size, "The game's EBOOT couldn't be kept as EBOOT.BIN.ORIG.");
        return -1;
    }
    FILE *file = fopen(eboot, "wb");
    if (file)
        fclose(file);
    file = fopen(marker, "wb");
    if (file)
        fclose(file);
    return 0;
}

int sys_eboot_restore(const SysGame *game, char *error, size_t error_size)
{
    char eboot[1024], orig[1024], marker[1024];
    eboot_path(game->title, "EBOOT.BIN", eboot, sizeof(eboot));
    eboot_path(game->title, "EBOOT.BIN.ORIG", orig, sizeof(orig));
    eboot_path(game->title, "EBOOT.BIN.PATCHWORK", marker, sizeof(marker));
    if (rename(orig, eboot) != 0)
    {
        snprintf(error, error_size, "EBOOT.BIN.ORIG couldn't be put back.");
        return -1;
    }
    remove(marker);
    return 0;
}
