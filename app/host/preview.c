// Draws the app's screens on a computer, to look at the layout without a console: the app itself
// (app.c, ui.c) on made-up files in a folder (system_host.c), driven with the pad's keys, each screen
// saved as BMPs at each of the PS3's canvases (as platform_ps3.c picks them):
//   <name>-720.bmp     1280x720, the canvas at 720p (and at 480p/576p in 16:9)
//   <name>-1080.bmp    1920x1080, at 1080i/1080p
//   <name>-4x3.bmp     960x720, at 480p/576p on a 4:3 TV
//   <name>-480.bmp     the 4:3 canvas scaled to 720x480, as the RSX hands it to an SD TV
//   <name>-safe.bmp    720p with the TV's title-safe area (90%) outlined in red
// preview <folder> [circle]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "font.h"
#include "host.h"
#include "model.h"
#include "system.h"

static uint32_t canvas[1920 * 1080];
static uint32_t small[720 * 480];
static const char *folder;

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v, p[1] = (unsigned char)(v >> 8), p[2] = (unsigned char)(v >> 16),
    p[3] = (unsigned char)(v >> 24);
}

static void save_bmp(const char *name, const char *suffix, const uint32_t *pixels, int width, int height)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s-%s.bmp", folder, name, suffix);
    FILE *file = fopen(path, "wb");
    if (!file)
    {
        perror(path);
        exit(1);
    }
    unsigned row = (unsigned)width * 3, size = row * (unsigned)height;
    unsigned char head[54] = {'B', 'M'};
    put32(head + 2, 54 + size);
    put32(head + 10, 54);
    put32(head + 14, 40);
    put32(head + 18, (uint32_t)width);
    put32(head + 22, (uint32_t)height);
    head[26] = 1;
    head[28] = 24;
    put32(head + 34, size);
    fwrite(head, 1, sizeof(head), file);
    static unsigned char line[1920 * 3];
    for (int y = height - 1; y >= 0; --y)
    {
        for (int x = 0; x < width; ++x)
        {
            uint32_t px = pixels[y * width + x];
            line[x * 3] = (unsigned char)px, line[x * 3 + 1] = (unsigned char)(px >> 8),
                     line[x * 3 + 2] = (unsigned char)(px >> 16);
        }
        fwrite(line, 1, row, file);
    }
    fclose(file);
}

// Two pixels mixed, weight w (0 to 256) of the second
static uint32_t mix(uint32_t a, uint32_t b, uint32_t w)
{
    uint32_t rb = (((a & 0xff00ffu) * (256 - w) + (b & 0xff00ffu) * w) >> 8) & 0xff00ffu;
    uint32_t g = (((a & 0x00ff00u) * (256 - w) + (b & 0x00ff00u) * w) >> 8) & 0x00ff00u;
    return 0xff000000u | rb | g;
}

// The canvas to 720x480, bilinear, as the RSX's scaled transfer does it
static void downscale(int width, int height)
{
    for (int y = 0; y < 480; y++)
        for (int x = 0; x < 720; x++)
        {
            float sx = (x + 0.5f) * width / 720.0f - 0.5f, sy = (y + 0.5f) * height / 480.0f - 0.5f;
            int x0 = (int)sx, y0 = (int)sy;
            int x1 = x0 + 1 < width ? x0 + 1 : x0, y1 = y0 + 1 < height ? y0 + 1 : y0;
            uint32_t wx = (uint32_t)((sx - x0) * 256), wy = (uint32_t)((sy - y0) * 256);
            uint32_t top = mix(canvas[y0 * width + x0], canvas[y0 * width + x1], wx);
            uint32_t bottom = mix(canvas[y1 * width + x0], canvas[y1 * width + x1], wx);
            small[y * 720 + x] = mix(top, bottom, wy);
        }
}

static void draw_at(const UiScreen *screen, int width, int height)
{
    ui_canvas(width, height);
    ui_draw(canvas, screen);
}

static void shot(const char *name)
{
    const UiScreen *screen = app_build();
    draw_at(screen, 1280, 720);
    save_bmp(name, "720", canvas, 1280, 720);
    // The safe area: 5% in from each side
    for (int x = 64; x < 1216; x++)
        canvas[36 * 1280 + x] = canvas[683 * 1280 + x] = 0xffff0000u;
    for (int y = 36; y < 684; y++)
        canvas[y * 1280 + 64] = canvas[y * 1280 + 1215] = 0xffff0000u;
    save_bmp(name, "safe", canvas, 1280, 720);
    draw_at(screen, 1920, 1080);
    save_bmp(name, "1080", canvas, 1920, 1080);
    draw_at(screen, 960, 720);
    save_bmp(name, "4x3", canvas, 960, 720);
    downscale(960, 720);
    save_bmp(name, "480", small, 720, 480);
    printf("%s\n", name);
}

static void press(unsigned keys)
{
    app_input(keys);
}

void app_present(void)
{
}

void app_keys_resync(void)
{
}

// A PARAM.SFO with these string values (key, value, key, value, ..., NULL)
static void write_sfo(const char *path, ...)
{
    const char *pairs[16];
    unsigned count = 0;
    __builtin_va_list args;
    __builtin_va_start(args, path);
    for (const char *k; (k = __builtin_va_arg(args, const char *)) != NULL && count < 16;)
        pairs[count++] = k;
    __builtin_va_end(args);
    unsigned entries = count / 2;
    unsigned char sfo[1024] = {0, 'P', 'S', 'F', 1, 1, 0, 0};
    unsigned keys = 20 + entries * 16, key_at = 0;
    for (unsigned i = 0; i < entries; i++)
        key_at += (unsigned)strlen(pairs[i * 2]) + 1;
    unsigned values = keys + ((key_at + 3) & ~3u), value_at = 0;
    put32(sfo + 8, keys);
    put32(sfo + 12, values);
    put32(sfo + 16, entries);
    key_at = 0;
    for (unsigned i = 0; i < entries; i++)
    {
        unsigned char *e = sfo + 20 + i * 16;
        unsigned length = (unsigned)strlen(pairs[i * 2 + 1]) + 1, room = (length + 3) & ~3u;
        e[0] = (unsigned char)key_at, e[1] = (unsigned char)(key_at >> 8), e[2] = 0x04, e[3] = 0x02;
        put32(e + 4, length);
        put32(e + 8, room);
        put32(e + 12, value_at);
        memcpy(sfo + keys + key_at, pairs[i * 2], strlen(pairs[i * 2]) + 1);
        memcpy(sfo + values + value_at, pairs[i * 2 + 1], length);
        key_at += (unsigned)strlen(pairs[i * 2]) + 1;
        value_at += room;
    }
    sys_write(path, sfo, values + value_at);
}

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        fprintf(stderr, "preview <folder> [circle]\n");
        return 2;
    }
    folder = argv[1];
    host_circle_confirms = argc > 2 && strcmp(argv[2], "circle") == 0;
    snprintf(host_root, sizeof(host_root), "%s/root", folder);
    host_make_folders(host_root);
    if (font_init() < 0 || ui_init() < 0)
        return 1;
    ui_set_circle_confirms(host_circle_confirms);

    // A PS3 with a European LittleBigPlanet 2 disc's update, a digital LittleBigPlanet, and a North
    // American LittleBigPlanet 3 disc in the drive with no update; the app's plugin, none installed yet
    write_sfo("/dev_hdd0/game/BCES00850/PARAM.SFO", "APP_VER", "01.33", "CATEGORY", "GD", "TITLE_ID", "BCES00850",
              NULL);
    write_sfo("/dev_hdd0/game/NPUA80472/PARAM.SFO", "APP_VER", "01.30", "CATEGORY", "HG", "TITLE_ID", "NPUA80472",
              NULL);
    write_sfo("/dev_bdvd/PS3_GAME/PARAM.SFO", "APP_VER", "01.00", "CATEGORY", "DG", "TITLE_ID", "BCUS98362", NULL);
    sys_write(PW_BUNDLED_PLUGIN, "SCE\0patchwork 2.0", 18);
    const char *saved = "[[server]]\nname = \"Refresh\"\nurl = \"http://refresh.example.com:10061/lbp\"\n"
                        "digest_key = \"CustomServerDigest\"\n\n[[server]]\nname = \"Pigna\"\n"
                        "url = \"http://lbp.pigna.casa/lbp\"\nresource_url = \"http://cdn.pigna.casa/lbp\"\n"
                        "digest_key = \"CustomServerDigest\"\n";
    sys_write(PW_SERVERS_FILE, saved, strlen(saved));

    app_load();
    shot("01-home-new");
    press(KEY_CONFIRM); // Install plugin
    shot("02-installed");
    press(KEY_CONFIRM); // OK
    press(KEY_CONFIRM); // Settings
    shot("03-settings");
    press(KEY_RIGHT); // Server: Refresh
    press(KEY_DOWN);
    press(KEY_RIGHT); // Lobby password: On
    shot("04-settings-changed");
    press(KEY_SQUARE); // A new password
    press(KEY_DOWN);   // Update check
    press(KEY_LEFT);   // Off
    shot("05-settings-password");
    press(KEY_START);
    shot("06-applied");
    press(KEY_CONFIRM);
    press(KEY_BACK);
    shot("07-home");
    press(KEY_DOWN); // Servers
    press(KEY_CONFIRM);
    shot("08-servers");
    press(KEY_CONFIRM); // Refresh
    shot("09-server");
    press(KEY_DOWN); // Resource URL
    host_typed = "https://cdn.example.com/lbp";
    press(KEY_CONFIRM);
    press(KEY_START); // Refused: https
    shot("10-server-refused");
    press(KEY_CONFIRM);
    press(KEY_TRIANGLE); // Cleared
    press(KEY_BACK);
    press(KEY_DOWN);
    press(KEY_DOWN);
    press(KEY_DOWN); // Autodiscover
    host_typed = "lbp.example.com";
    host_http_reply = "{\"version\":4,\"serverBrand\":\"Example LBP\",\"url\":\"https://lbp.example.com/lbp\","
                      "\"usesCustomDigestKey\":true}";
    press(KEY_CONFIRM);
    shot("11-autodiscover");
    press(KEY_CONFIRM);
    press(KEY_BACK);
    press(KEY_BACK);
    press(KEY_DOWN);
    press(KEY_DOWN); // LittleBigPlanet 3, its disc not updated
    press(KEY_DOWN);
    press(KEY_DOWN);
    shot("12-home-game");
    press(KEY_CONFIRM);
    shot("13-game");
    press(KEY_CONFIRM);

    // A config the plugin can't read, and a plugin from elsewhere
    const char *broken = "[patchwork]\nserver_url = \"http://a/lbp\"\nenable_join_key = yes\n";
    sys_write(PW_CONFIG_PATH, broken, strlen(broken));
    sys_write(PW_PLUGIN_PATH, "SCE\0patchwork 1.9", 18);
    app_load();
    shot("14-home-warning");
    font_close();
    return 0;
}
