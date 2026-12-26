// system.h on the PS3: cellFs for the files, cellOskDialog for the keyboard, cellHttp for AutoDiscover
#include "system.h"

#include <cell/cell_fs.h>
#include <cell/http.h>
#include <cell/ssl.h>
#include <cell/sysmodule.h>
#include <cell/sysutil.h>
#include <cell/sysutil_oskdialog.h>
#include <cell/sysutil_sysparam.h>
#include <netex/net.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/memory.h>
#include <sys/random_number.h>

#include "platform.h"

char *sys_read(const char *path, size_t *size)
{
    int fd;
    CellFsStat status;
    if (cellFsStat(path, &status) != CELL_FS_SUCCEEDED || (status.st_mode & CELL_FS_S_IFDIR) ||
        // Nothing the app reads is anywhere near this: a plugin, a config, a PARAM.SFO
        status.st_size > 8 * 1024 * 1024)
        return NULL;
    if (cellFsOpen(path, CELL_FS_O_RDONLY, &fd, NULL, 0) != CELL_FS_SUCCEEDED)
        return NULL;
    size_t length = (size_t)status.st_size, done = 0;
    char *data = malloc(length + 1);
    while (data && done < length)
    {
        uint64_t n = 0;
        if (cellFsRead(fd, data + done, length - done, &n) != CELL_FS_SUCCEEDED || n == 0)
            break;
        done += (size_t)n;
    }
    cellFsClose(fd);
    if (!data || done != length)
    {
        free(data);
        return NULL;
    }
    data[done] = '\0';
    if (size)
        *size = done;
    return data;
}

// Every folder above path ("/dev_hdd0/plugins", "/dev_hdd0/plugins/patchwork" for its patchwork.toml)
static void make_folders(const char *path)
{
    char folder[256];
    // Past /dev_hdd0, which is there
    const char *start = strchr(path + 1, '/');
    for (const char *slash = start ? strchr(start + 1, '/') : NULL; slash; slash = strchr(slash + 1, '/'))
    {
        size_t n = (size_t)(slash - path);
        if (n >= sizeof(folder))
            return;
        memcpy(folder, path, n);
        folder[n] = '\0';
        cellFsMkdir(folder, 0777);
    }
}

static int write_file(const char *path, const void *data, size_t size)
{
    int fd;
    int rc = cellFsOpen(path, CELL_FS_O_WRONLY | CELL_FS_O_CREAT | CELL_FS_O_TRUNC, &fd, NULL, 0);
    if (rc != CELL_FS_SUCCEEDED)
        return rc < 0 ? rc : -1;
    size_t done = 0;
    while (done < size)
    {
        uint64_t n = 0;
        if (cellFsWrite(fd, (const char *)data + done, size - done, &n) != CELL_FS_SUCCEEDED || n == 0)
            break;
        done += (size_t)n;
    }
    int closed = cellFsClose(fd);
    // Readable by everyone: cellFsOpen creates it 0600, which a game's process can't open (the plugin
    // and its configuration are read from inside the game)
    cellFsChmod(path, 0666);
    return done == size && closed == CELL_FS_SUCCEEDED ? 0 : -1;
}

// Written beside it first, then put in its place: a write cut short (the console switched off) leaves
// the old file, not half a new one
int sys_write(const char *path, const void *data, size_t size)
{
    char temporary[300];
    make_folders(path);
    snprintf(temporary, sizeof(temporary), "%s.new", path);
    int rc = write_file(temporary, data, size);
    if (rc < 0)
    {
        cellFsUnlink(temporary);
        return rc;
    }
    cellFsUnlink(path);
    if (cellFsRename(temporary, path) != CELL_FS_SUCCEEDED)
    {
        cellFsUnlink(temporary);
        return write_file(path, data, size);
    }
    return 0;
}

int sys_exists(const char *path)
{
    CellFsStat status;
    return cellFsStat(path, &status) == CELL_FS_SUCCEEDED;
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

// A digital game, or a disc game's update (CATEGORY GD), is in /dev_hdd0/game/<title>; a disc in the
// drive has its PARAM.SFO in /dev_bdvd/PS3_GAME. host/system_host.c reads them the same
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

// The .sprx is signed and encrypted, so its version can't be read from it: the app's own is compared
// with the one installed instead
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

// ---- The keyboard ----

#define OSK_MEMORY (4 * 1024 * 1024)

static volatile int osk_finished, osk_unloaded;
static uint16_t osk_result[CELL_OSKDIALOG_STRING_SIZE + 1];
static CellOskDialogCallbackReturnParam osk_return;

static void osk_event(uint64_t status, uint64_t parameter)
{
    (void)parameter;
    if (status == CELL_SYSUTIL_OSKDIALOG_FINISHED)
    {
        // Closed (entered or cancelled): its text read as it unloads
        memset(&osk_return, 0, sizeof(osk_return));
        // How many characters fit: left at 0, the keyboard gives back none
        osk_return.numCharsResultString = CELL_OSKDIALOG_STRING_SIZE;
        osk_return.pResultString = osk_result;
        cellOskDialogUnloadAsync(&osk_return);
        osk_finished = 1;
    }
    else if (status == CELL_SYSUTIL_OSKDIALOG_UNLOADED)
        osk_unloaded = 1;
}

// UTF-8 into UTF-16 (the Basic Multilingual Plane), size characters at most with the 0
static void to_utf16(const char *in, uint16_t *out, size_t size)
{
    size_t n = 0;
    const unsigned char *s = (const unsigned char *)in;
    while (*s && n + 1 < size)
    {
        unsigned c = *s++;
        int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        if (extra)
            c &= 0x3fu >> extra;
        for (int i = 0; i < extra && (*s & 0xc0) == 0x80; i++)
            c = c << 6 | (*s++ & 0x3fu);
        out[n++] = c > 0xffff ? '?' : (uint16_t)c;
    }
    out[n] = 0;
}

// UTF-16 into UTF-8, cut at a character when it doesn't fit; control characters left out
static void to_utf8(const uint16_t *in, char *out, size_t size)
{
    size_t n = 0;
    for (; *in; in++)
    {
        unsigned c = *in;
        char bytes[3];
        size_t length = 0;
        if (c < 0x20 || c == 0x7f)
            continue;
        if (c < 0x80)
            bytes[length++] = (char)c;
        else if (c < 0x800)
            bytes[length++] = (char)(0xc0 | c >> 6), bytes[length++] = (char)(0x80 | (c & 0x3f));
        else
            bytes[length++] = (char)(0xe0 | c >> 12), bytes[length++] = (char)(0x80 | ((c >> 6) & 0x3f)),
            bytes[length++] = (char)(0x80 | (c & 0x3f));
        if (n + length + 1 > size)
            break;
        memcpy(out + n, bytes, length);
        n += length;
    }
    if (size)
        out[n] = '\0';
}

int sys_keyboard(const char *title, const char *initial, SysKeyboard kind, size_t max, char *out, size_t size,
                 void (*present)(void))
{
    static uint16_t message[128], init_text[CELL_OSKDIALOG_STRING_SIZE + 1];
    to_utf16(title, message, sizeof(message) / sizeof(message[0]));
    to_utf16(initial, init_text, sizeof(init_text) / sizeof(init_text[0]));
    if (max > CELL_OSKDIALOG_STRING_SIZE)
        max = CELL_OSKDIALOG_STRING_SIZE;

    sys_memory_container_t container;
    if (sys_memory_container_create(&container, OSK_MEMORY) != 0)
        return 0;
    osk_finished = osk_unloaded = 0;
    memset(osk_result, 0, sizeof(osk_result));
    platform_on_event(osk_event);

    // A URL's panel (/, :, .) when it's an address; no line breaks either way
    unsigned panels = kind == SYS_KEYBOARD_URL ? CELL_OSKDIALOG_PANELMODE_URL | CELL_OSKDIALOG_PANELMODE_ALPHABET
                                               : CELL_OSKDIALOG_PANELMODE_ALPHABET | CELL_OSKDIALOG_PANELMODE_NUMERAL;
    cellOskDialogAddSupportLanguage(panels);
    cellOskDialogSetLayoutMode(CELL_OSKDIALOG_LAYOUTMODE_X_ALIGN_CENTER | CELL_OSKDIALOG_LAYOUTMODE_Y_ALIGN_CENTER);
    CellOskDialogParam parameters;
    memset(&parameters, 0, sizeof(parameters));
    parameters.allowOskPanelFlg = panels;
    parameters.firstViewPanel =
        kind == SYS_KEYBOARD_URL ? CELL_OSKDIALOG_PANELMODE_URL : CELL_OSKDIALOG_PANELMODE_ALPHABET;
    parameters.prohibitFlgs = CELL_OSKDIALOG_NO_RETURN;
    CellOskDialogInputFieldInfo field;
    memset(&field, 0, sizeof(field));
    field.message = message;
    field.init_text = init_text;
    field.limit_length = (int)max;

    // The screen under it, shown again every vertical blank while it's open
    present();
    if (cellOskDialogLoadAsync(container, &parameters, &field) != 0)
    {
        platform_on_event(NULL);
        sys_memory_container_destroy(container);
        return 0;
    }
    while (!osk_unloaded)
    {
        if (platform_exit_requested())
        {
            // Quitting: the keyboard goes, and the app after it
            cellOskDialogAbort();
        }
        platform_show_again();
    }
    platform_on_event(NULL);
    sys_memory_container_destroy(container);
    if (!osk_finished || osk_return.result != CELL_OSKDIALOG_INPUT_FIELD_RESULT_OK)
        return osk_return.result == CELL_OSKDIALOG_INPUT_FIELD_RESULT_NO_INPUT_TEXT ? (out[0] = '\0', 1) : 0;
    osk_result[CELL_OSKDIALOG_STRING_SIZE] = 0;
    to_utf8(osk_result, out, size);
    return 1;
}

int sys_circle_confirms(void)
{
    int assign = CELL_SYSUTIL_ENTER_BUTTON_ASSIGN_CROSS;
    return cellSysutilGetSystemParamInt(CELL_SYSUTIL_SYSTEMPARAM_ID_ENTER_BUTTON_ASSIGN, &assign) == 0 &&
           assign == CELL_SYSUTIL_ENTER_BUTTON_ASSIGN_CIRCLE;
}

void sys_random(unsigned char *out, size_t size)
{
    if (sys_get_random_number(out, size) != 0)
        for (size_t i = 0; i < size; i++)
            out[i] = (unsigned char)(platform_now_ms() * 2654435761u >> (i % 24));
}

// ---- HTTP ----

#define SSL_POOL_SIZE (256 * 1024)
#define HTTP_POOL_SIZE (128 * 1024)
#define HTTP_TIMEOUT_USEC (10 * 1000 * 1000)

// Every certificate taken: the PS3's authorities are too old for most servers', and AutoDiscover only
// fills in what the user checks before saving
static int accept_any_certificate(uint32_t verify_error, CellSslCert const certs[], int count, const char *host,
                                  CellHttpSslId id, void *user)
{
    (void)verify_error, (void)certs, (void)count, (void)host, (void)id, (void)user;
    return 0;
}

static int modules_loaded;

int sys_http_get(const char *url, char *out, size_t size, char *error, size_t error_size)
{
    static void *ssl_pool, *http_pool;
    int result = -1, net_up = 0, ssl_up = 0, http_up = 0, https_up = 0, client_up = 0, trans_up = 0;
    CellHttpClientId client;
    CellHttpTransId trans;
    char *certs = NULL;
    size_t certs_size = 0, length = 0;
    int32_t status = 0;
    int err;
    error[0] = '\0';
    out[0] = '\0';

    if (!modules_loaded)
    {
        if ((err = cellSysmoduleLoadModule(CELL_SYSMODULE_NET)) < 0 || (err = cellSysmoduleLoadModule(CELL_SYSMODULE_HTTP)) < 0 ||
            (err = cellSysmoduleLoadModule(CELL_SYSMODULE_HTTP_UTIL)) < 0 || (err = cellSysmoduleLoadModule(CELL_SYSMODULE_SSL)) < 0 ||
            (err = cellSysmoduleLoadModule(CELL_SYSMODULE_HTTPS)) < 0)
        {
            snprintf(error, error_size, "The PS3's network library didn't load (0x%08X).", (unsigned)err);
            return -1;
        }
        modules_loaded = 1;
    }
    if (!ssl_pool)
        ssl_pool = malloc(SSL_POOL_SIZE);
    if (!http_pool)
        http_pool = malloc(HTTP_POOL_SIZE);
    if (!ssl_pool || !http_pool)
    {
        snprintf(error, error_size, "Out of memory.");
        return -1;
    }
    if ((err = sys_net_initialize_network()) < 0)
    {
        snprintf(error, error_size, "The network didn't start (0x%08X).", (unsigned)err);
        goto end;
    }
    net_up = 1;
    if ((err = cellSslInit(ssl_pool, SSL_POOL_SIZE)) < 0)
        goto failed;
    ssl_up = 1;
    if ((err = cellSslCertificateLoader(CELL_SSL_LOAD_CERT_ALL, NULL, 0, &certs_size)) < 0 || !certs_size ||
        !(certs = malloc(certs_size)) || (err = cellSslCertificateLoader(CELL_SSL_LOAD_CERT_ALL, certs, certs_size, NULL)) < 0)
        goto failed;
    if ((err = cellHttpInit(http_pool, HTTP_POOL_SIZE)) < 0)
        goto failed;
    http_up = 1;
    CellHttpsData ca_list = {certs, certs_size};
    if ((err = cellHttpsInit(1, &ca_list)) < 0)
        goto failed;
    https_up = 1;
    if ((err = cellHttpCreateClient(&client)) < 0)
        goto failed;
    client_up = 1;
    cellHttpClientSetUserAgent(client, "PatchworkApp/" PATCHWORK_APP_VERSION " (PS3)");
    cellHttpClientSetConnTimeout(client, HTTP_TIMEOUT_USEC);
    cellHttpClientSetSendTimeout(client, HTTP_TIMEOUT_USEC);
    cellHttpClientSetRecvTimeout(client, HTTP_TIMEOUT_USEC);
    cellHttpClientSetSslCallback(client, accept_any_certificate, NULL);

    char uri_pool[512];
    CellHttpUri uri;
    if ((err = cellHttpUtilParseUri(&uri, url, uri_pool, sizeof(uri_pool), NULL)) < 0)
    {
        snprintf(error, error_size, "That isn't an address the PS3 can ask.");
        goto end;
    }
    if ((err = cellHttpCreateTransaction(&trans, client, CELL_HTTP_METHOD_GET, &uri)) < 0)
        goto failed;
    trans_up = 1;
    CellHttpHeader accept = {"Accept", "application/json"};
    cellHttpRequestAddHeader(trans, &accept);
    if ((err = cellHttpSendRequest(trans, NULL, 0, NULL)) < 0)
    {
        snprintf(error, error_size, "Couldn't reach the server (0x%08X).", (unsigned)err);
        goto end;
    }
    if ((err = cellHttpResponseGetStatusCode(trans, &status)) < 0)
        goto failed;
    if (status != 200)
    {
        snprintf(error, error_size, "The server answered %d.", (int)status);
        goto end;
    }
    while (length + 1 < size)
    {
        size_t received = 0;
        if ((err = cellHttpRecvResponse(trans, out + length, size - 1 - length, &received)) < 0)
            goto failed;
        if (received == 0)
            break;
        length += received;
    }
    out[length] = '\0';
    result = 0;
    goto end;

failed:
    snprintf(error, error_size, "The request failed (0x%08X).", (unsigned)err);
end:
    if (trans_up)
        cellHttpDestroyTransaction(trans);
    if (client_up)
        cellHttpDestroyClient(client);
    if (https_up)
        cellHttpsEnd();
    if (http_up)
        cellHttpEnd();
    if (ssl_up)
        cellSslEnd();
    free(certs);
    if (net_up)
        sys_net_finalize_network();
    return result;
}
