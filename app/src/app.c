// The Patchwork app for the PS3: installs the plugin, patches the games' EBOOTs to load it (on the PS3
// itself: eboot_ps3.c), keeps a list of servers, and sets the server, lobby password and update check
// each game uses.
// The Vita app's screens (Patchwork-Vita/app/src/main.c): a game's screen is its settings, as there.
//
// What the app changes:
//   - /dev_hdd0/plugins/patchwork.sprx: the plugin this app carries, where patched EBOOTs load it from
//     (SPRXPatcher's path, which Refresher uses too)
//   - /dev_hdd0/plugins/patchwork/<title ID>.toml: a game's config, which the plugin reads at its start.
//     The app never writes patchwork.toml, the plugin's config for a game without one (Refresher's):
//     it only starts a game's settings from it
//   - /dev_hdd0/plugins/patchwork/servers.toml: the saved servers
//   - /dev_hdd0/game/<title ID>/USRDIR/EBOOT.BIN, when asked to patch a game: the game's own is kept in
//     EBOOT.BIN.ORIG, and EBOOT.BIN.PATCHWORK marks the one the app wrote
#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "model.h"
#include "system.h"

#define MAX_ITEMS 64

static SysGame games[64];
// The releases shown: those on the PS3
static unsigned shown[64], shown_count;
static PwServerList servers;
static SysPluginState plugin_state;

typedef enum
{
    CONFIG_NONE,
    CONFIG_READ,
    // There, but the plugin reads none of it (too big, or not TOML it reads)
    CONFIG_UNREADABLE,
} ConfigState;

// patchwork.toml (Refresher's, or set up by hand), which a game's settings start from: a new console's
// settings when it has none the plugin reads
static PwConfig config;
// Each game's config (<title ID>.toml), by its index in games. NONE: none yet
static PwConfig game_config[64];
static ConfigState game_config_state[64];

static void game_config_path(const SysGame *game, char *path, size_t size)
{
    snprintf(path, size, PW_GAME_CONFIG_FORMAT, game->title->title_id);
}


static void save_servers(void)
{
    static char text[PW_MAX_SERVERS * 900 + 64];
    int length = pw_servers_format(&servers, text, sizeof(text));
    if (length > 0)
        sys_write(PW_SERVERS_FILE, text, (size_t)length);
}

// wanted written to path, for the plugin: 0, or -1 with problem saying why not
static int write_config(const char *path, const PwConfig *wanted, const char **problem)
{
    static char text[PW_CONFIG_MAX_SIZE + 1];
    *problem = pw_config_problem(wanted);
    if (*problem)
        return -1;
    int length = pw_config_format(wanted, text, sizeof(text));
    if (length < 0)
    {
        *problem = "The settings come to more than the 1023 bytes the plugin reads: shorten the lobby password, or the "
                   "server's URLs.";
        return -1;
    }
    if (sys_write(path, text, (size_t)length) < 0)
    {
        static char message[160];
        snprintf(message, sizeof(message), "%s couldn't be written.", path);
        *problem = message;
        return -1;
    }
    return 0;
}

// A game's config written for the plugin, and kept as the app's: 0, or -1 with problem saying why not
static int save_game_config(unsigned game, const PwConfig *wanted, const char **problem)
{
    char path[96];
    game_config_path(&games[game], path, sizeof(path));
    if (write_config(path, wanted, problem) < 0)
        return -1;
    game_config[game] = *wanted;
    game_config_state[game] = CONFIG_READ;
    return 0;
}

// The config at path as the plugin reads it, into out; a new console's settings when it has none
static ConfigState read_config(const char *path, PwConfig *out, char *error, size_t error_size)
{
    char *text = sys_read(path, NULL);
    ConfigState state = CONFIG_READ;
    error[0] = '\0';
    if (!text)
    {
        pw_config_default(out);
        state = CONFIG_NONE;
    }
    else if (pw_config_parse(text, out, error, error_size) != PW_CONFIG_OK)
    {
        // The plugin reads none of it: the app starts from a new console's settings
        pw_config_default(out);
        state = CONFIG_UNREADABLE;
    }
    free(text);
    return state;
}

// A server the plugin uses that isn't saved yet (set up by hand, or by Refresher) is added to the list
static void add_unsaved_server(const PwConfig *c)
{
    const char *url = c->server_url;
    if (!url[0] || pw_servers_find(&servers, url) >= 0 || servers.count >= PW_MAX_SERVERS)
        return;
    PwServer *server = &servers.items[servers.count++];
    memset(server, 0, sizeof(*server));
    pw_url_host(url, server->name, sizeof(server->name));
    pw_copy(server->url, sizeof(server->url), url);
    pw_copy(server->resource_url, sizeof(server->resource_url), c->resource_url);
    pw_copy(server->digest_key, sizeof(server->digest_key), c->digest_key);
}

void app_load(void)
{
    plugin_state = sys_plugin_state();

    char *text = sys_read(PW_SERVERS_FILE, NULL);
    if (text)
        pw_servers_parse(text, &servers);
    else
        memset(&servers, 0, sizeof(servers));
    free(text);
    unsigned saved = servers.count;

    char error[128];
    if (read_config(PW_CONFIG_PATH, &config, error, sizeof(error)) == CONFIG_READ)
        add_unsaved_server(&config);

    shown_count = 0;
    for (unsigned i = 0; i < PW_TITLE_COUNT && i < sizeof(games) / sizeof(games[0]); i++)
    {
        char path[96];
        int there = sys_game_read(&PW_TITLES[i], &games[i]);
        game_config_path(&games[i], path, sizeof(path));
        game_config_state[i] = read_config(path, &game_config[i], error, sizeof(error));
        if (game_config_state[i] == CONFIG_READ)
            add_unsaved_server(&game_config[i]);
        // A game set up here stays listed while it's away (its disc out)
        if (there || game_config_state[i] != CONFIG_NONE)
            shown[shown_count++] = i;
    }
    if (servers.count != saved)
        save_servers();
}

typedef void (*Action)(void);

static struct
{
    int open;
    char title[96], text[1024];
    // Set for a question: what Confirm does
    Action confirm;
    // Shown while the app waits for something, with no buttons
    int waiting;
} popup;

static void tell(const char *title, const char *text)
{
    popup.open = 1;
    popup.waiting = 0;
    popup.confirm = NULL;
    pw_copy(popup.title, sizeof(popup.title), title);
    pw_copy(popup.text, sizeof(popup.text), text);
}

static void ask(const char *title, const char *text, Action confirm)
{
    tell(title, text);
    popup.confirm = confirm;
}

static void install_plugin(void)
{
    int updating = plugin_state == SYS_PLUGIN_OTHER;
    if (sys_plugin_copy() < 0)
    {
        tell(updating ? "Couldn't update the plugin" : "Couldn't install the plugin",
             "/dev_hdd0/plugins/patchwork.sprx couldn't be written.");
        return;
    }
    plugin_state = SYS_PLUGIN_CURRENT;
    tell(updating ? "Plugin updated" : "Plugin installed",
         updating ? "The games load it the next time they start."
                  : "Patchwork " PATCHWORK_APP_VERSION " is in /dev_hdd0/plugins/patchwork.sprx.\n"
                    "\n"
                    "The games load it once their EBOOT is patched: select each game on the main screen, to "
                    "patch it and choose its server.");
}

typedef enum
{
    SCREEN_HOME,
    SCREEN_SETTINGS,
    SCREEN_SERVERS,
    SCREEN_SERVER,
} Screen;

static Screen screen = SCREEN_HOME;
static unsigned selected[4];
// The game whose screen is open, by its index in games
static unsigned settings_game;
// Its settings as changed on its screen, which START applies
static PwConfig draft;
// The password typed for it, kept while the lobby password is Off or Random so On brings it back
static char draft_key[PW_KEY_SIZE];

typedef enum
{
    LOBBY_OFF,
    LOBBY_RANDOM,
    LOBBY_ON,
} LobbyMode;

// Chosen on the screen: On with no password yet is still On there, though the file can't tell it from
// Random
static LobbyMode draft_mode;

// Off keeps the key in the file (the plugin doesn't use it then); Random has none
static void set_lobby_mode(LobbyMode mode)
{
    draft_mode = mode;
    draft.enable_join_key = mode != LOBBY_OFF;
    pw_copy(draft.join_key, sizeof(draft.join_key), mode == LOBBY_RANDOM ? "" : draft_key);
}

static LobbyMode config_lobby_mode(const PwConfig *c)
{
    return !c->enable_join_key ? LOBBY_OFF : c->join_key[0] ? LOBBY_ON : LOBBY_RANDOM;
}

// The server being edited, and which one it is in the list (-1 for a new one)
static PwServer editing;
static int editing_index;

// The server on its screen differs from the saved one
static int server_changed(void)
{
    if (editing_index < 0)
        return editing.name[0] || editing.url[0] || editing.resource_url[0];
    const PwServer *saved = &servers.items[editing_index];
    return strcmp(editing.name, saved->name) || strcmp(editing.url, saved->url) ||
           strcmp(editing.resource_url, saved->resource_url) || strcmp(editing.digest_key, saved->digest_key);
}

static UiItem items[MAX_ITEMS];
static unsigned item_count;
// The screen's texts, made afresh each frame
static char texts[MAX_ITEMS * 2][192];
static unsigned text_count;

static char *new_text(void)
{
    return texts[text_count++ % (MAX_ITEMS * 2)];
}

// What each item is, on the home and settings screens
typedef enum
{
    ITEM_HEADING,
    ITEM_INSTALL,
    ITEM_SERVERS,
    ITEM_GAME,
    ITEM_SERVER,
    ITEM_LOBBY,
    ITEM_PASSWORD,
    ITEM_UPDATES,
    // On a game's screen: its EBOOT, to patch or restore
    ITEM_EBOOT,
    // On the servers' screens, where the selection's place says what it is
    ITEM_PLAIN,
} ItemKind;
static ItemKind item_kind[MAX_ITEMS];
static unsigned item_game[MAX_ITEMS];

static UiItem *add_item(ItemKind kind, const char *label)
{
    item_kind[item_count] = kind;
    UiItem *item = &items[item_count++];
    memset(item, 0, sizeof(*item));
    item->label = label;
    return item;
}

static const char *server_name(const PwConfig *c)
{
    if (!c->server_url[0])
        return "None";
    int index = pw_servers_find(&servers, c->server_url);
    return index >= 0 ? servers.items[index].name : c->server_url;
}

// The draft differs from what the plugin has
static int draft_changed(void)
{
    // A game not set up yet: changed from the settings its screen started from
    ConfigState state = game_config_state[settings_game];
    const PwConfig *a = &draft, *b = state == CONFIG_READ ? &game_config[settings_game] : &config;
    return state == CONFIG_UNREADABLE || strcmp(a->server_url, b->server_url) ||
           strcmp(a->resource_url, b->resource_url) || strcmp(a->digest_key, b->digest_key) ||
           strcmp(a->join_key, b->join_key) || a->enable_join_key != b->enable_join_key ||
           a->enable_updates != b->enable_updates;
}

// "LittleBigPlanet 2  -  Europe"
static void game_name(const SysGame *game, char *out, size_t size)
{
    snprintf(out, size, "%s  -  %s", pw_series_name(game->title->series), game->title->region);
}

static int game_supported(const SysGame *game)
{
    return pw_build_supported(game->title, game->version);
}

static void describe_version(const SysGame *game, char *out, size_t size)
{
    const char *where = game->on_hdd ? (game->updated ? "" : ", digital") : ", disc";
    if (!game->version[0])
        snprintf(out, size, "Version unknown%s", where);
    else if (game_supported(game))
        snprintf(out, size, "Version %s%s", game->version, where);
    else
        snprintf(out, size, "Version %s%s: Patchwork patches %s, and leaves this build alone", game->version, where,
                 pw_supported_version(game->title));
}

static void build_home(UiScreen *s)
{
    // The plugin isn't the app's: the first thing on the screen
    if (plugin_state != SYS_PLUGIN_CURRENT)
    {
        int missing = plugin_state == SYS_PLUGIN_MISSING;
        UiItem *item = add_item(ITEM_INSTALL, missing ? "Install plugin" : "Update plugin");
        item->description = missing ? "Patchwork " PATCHWORK_APP_VERSION " into /dev_hdd0/plugins, where patched games load it"
                                    : "Another build is installed -> v" PATCHWORK_APP_VERSION;
        item->description_tone = UI_TONE_ORANGE;
    }

    UiItem *item = add_item(ITEM_SERVERS, "Servers");
    char *servers_text = new_text();
    if (servers.count == 0)
        snprintf(servers_text, 192, "None saved yet: add the servers your games can connect to");
    else
    {
        snprintf(servers_text, 192, "%u saved: ", servers.count);
        for (unsigned i = 0; i < servers.count; i++)
        {
            size_t n = strlen(servers_text);
            snprintf(servers_text + n, 192 - n, "%s%s", i ? ", " : "", servers.items[i].name);
        }
    }
    item->description = servers_text;

    if (shown_count)
        add_item(ITEM_HEADING, "Installed Games")->heading = 1;
    for (unsigned i = 0; i < shown_count; i++)
    {
        const SysGame *game = &games[shown[i]];
        char *label = new_text(), name[96];
        game_name(game, name, sizeof(name));
        snprintf(label, 192, "%s  (%s)", name, game->title->title_id);
        item_game[item_count] = shown[i];
        item = add_item(ITEM_GAME, label);
        // A disc without its update has no EBOOT the app can patch: nothing said
        item->choice = game->eboot == SYS_EBOOT_PATCHED ? "Patched" : game->eboot == SYS_EBOOT_NONE ? NULL : "Not patched";
        item->choice_tone = game->eboot == SYS_EBOOT_PATCHED ? UI_TONE_GREEN : UI_TONE_FADED;
        item->choice_first = item->choice_last = 1;
        char *description = new_text();
        describe_version(game, description, 192);
        // Its server, after the version, when it's a version Patchwork patches
        ConfigState state = game_config_state[shown[i]];
        const PwConfig *c = &game_config[shown[i]];
        if (game_supported(game))
        {
            size_t n = strlen(description);
            snprintf(description + n, 192 - n, "  -  %s",
                     state == CONFIG_NONE                ? "Not set up yet"
                     : state == CONFIG_UNREADABLE        ? "Its settings file can't be read"
                     : c->server_url[0]                  ? server_name(c)
                                                         : "No server: its own, with Patchwork's fixes");
        }
        item->description = description;
        item->description_tone = game_supported(game) && game_config_state[shown[i]] != CONFIG_UNREADABLE
                                     ? UI_TONE_FADED
                                     : UI_TONE_ORANGE;
    }

    if (plugin_state == SYS_PLUGIN_MISSING)
    {
        s->warning_title = "Patchwork isn't installed";
        s->warning_text = "Install it here, then patch each game: select it below";
    }
    else if (shown_count == 0)
    {
        s->warning_title = "No LittleBigPlanet found";
        s->warning_text = "None of its releases is installed in /dev_hdd0/game, nor in the disc drive";
    }
    static const UiHint hints[] = {{UI_GLYPH_DPAD, "Choose"}, {UI_GLYPH_CONFIRM, "Select"}};
    s->hints = hints;
    s->hint_count = 2;
}

static void build_settings(UiScreen *s)
{
    static char server_text[300], key_text[PW_KEY_SIZE + 16], title[128];
    const SysGame *game = &games[settings_game];
    char name[96];
    game_name(game, name, sizeof(name));
    snprintf(title, sizeof(title), "%s  (%s)", name, game->title->title_id);
    s->title = title;
    if (draft_changed())
    {
        s->note = "Not applied yet: ";
        s->note_glyph = UI_GLYPH_START;
        s->note_after = " applies the changes";
        s->note_tone = UI_TONE_ORANGE;
    }
    else if (plugin_state == SYS_PLUGIN_MISSING)
    {
        s->note = "The plugin isn't installed yet";
        s->note_tone = UI_TONE_ORANGE;
    }
    else if (game_config_state[settings_game] == CONFIG_UNREADABLE)
    {
        s->note = "The plugin can't read its settings file: START writes a new one";
        s->note_tone = UI_TONE_ORANGE;
    }
    else
        s->note = "The game reads them when it starts";

    int index = pw_servers_find(&servers, draft.server_url);
    UiItem *item = add_item(ITEM_SERVER, "Server");
    item->choice = draft.server_url[0] ? server_name(&draft) : "None";
    item->choice_tone = draft.server_url[0] ? UI_TONE_USUAL : UI_TONE_FADED;
    item->choice_first = !draft.server_url[0];
    item->choice_last = servers.count == 0 || index == (int)servers.count - 1;
    if (!draft.server_url[0])
        snprintf(server_text, sizeof(server_text),
                 servers.count ? "No server: the game keeps its own, with Patchwork's fixes"
                               : "No server: add one in Servers first");
    else
        snprintf(server_text, sizeof(server_text), "%s", draft.server_url);
    item->description = server_text;

    item = add_item(ITEM_LOBBY, "Lobby password");
    item->choice = draft_mode == LOBBY_OFF ? "Off" : draft_mode == LOBBY_RANDOM ? "Random" : "On";
    item->choice_tone = draft_mode == LOBBY_OFF ? UI_TONE_ORANGE : UI_TONE_USUAL;
    item->choice_first = draft_mode == LOBBY_OFF;
    item->choice_last = draft_mode == LOBBY_ON;
    item->description = draft_mode == LOBBY_OFF      ? "People can join you"
                        : draft_mode == LOBBY_RANDOM ? "A new password each start, no one should join you"
                                                     : "Only players with the same password can join you";

    if (draft_mode == LOBBY_ON)
    {
        item = add_item(ITEM_PASSWORD, "Password");
        snprintf(key_text, sizeof(key_text), "%s", draft_key[0] ? draft_key : "(none yet)");
        item->value = key_text;
        item->description = "Select it to type it: the same for everyone who plays together";
        item->description_tone = draft_key[0] ? UI_TONE_FADED : UI_TONE_ORANGE;
    }

    item = add_item(ITEM_UPDATES, "Update check");
    item->choice = draft.enable_updates ? "On" : "Off";
    item->choice_tone = UI_TONE_USUAL;
    item->choice_first = !draft.enable_updates;
    item->choice_last = draft.enable_updates;
    item->description = draft.enable_updates ? "At each start, the plugin asks GitHub whether a newer Patchwork is out"
                                             : "The plugin never asks GitHub for a newer release";

    {
        item = add_item(ITEM_EBOOT, "EBOOT");
        int supported = game_supported(game);
        switch (game->eboot)
        {
        case SYS_EBOOT_PATCHED:
            item->choice = "Patched";
            item->choice_tone = UI_TONE_GREEN;
            item->description = "It loads Patchwork. Select it to restore the game's own";
            break;
        case SYS_EBOOT_NONE:
            item->choice = "On the disc";
            item->choice_tone = UI_TONE_FADED;
            item->description = "A disc can't be patched: install the game's latest update first";
            item->description_tone = UI_TONE_ORANGE;
            break;
        default:
            item->choice = "Not patched";
            item->choice_tone = UI_TONE_FADED;
            item->description = supported ? "Select it to patch it, so it loads Patchwork"
                                          : "Update the game to the version Patchwork patches first";
            item->description_tone = supported ? UI_TONE_FADED : UI_TONE_ORANGE;
            break;
        }
        item->choice_first = item->choice_last = 1;
    }

    static const UiHint hints[] = {{UI_GLYPH_DPAD, "Change"},
                                   {UI_GLYPH_SQUARE, "New password"},
                                   {UI_GLYPH_START, "Apply"},
                                   {UI_GLYPH_BACK, "Back"}};
    s->hints = hints;
    s->hint_count = 4;
}

static void build_servers(UiScreen *s)
{
    s->title = "Servers";
    s->note = "Each game connects to the one chosen on its screen";
    for (unsigned i = 0; i < servers.count; i++)
    {
        UiItem *item = add_item(ITEM_PLAIN, servers.items[i].name);
        char *description = new_text();
        int used = 0;
        for (unsigned g = 0; g < sizeof(games) / sizeof(games[0]) && !used; g++)
            used = game_config_state[g] == CONFIG_READ && pw_servers_find(&servers, game_config[g].server_url) == (int)i;
        snprintf(description, 192, "%s%s", servers.items[i].url, used ? "  -  in use" : "");
        item->description = description;
        if (pw_server_problem(&servers.items[i]))
            item->description_tone = UI_TONE_ORANGE;
    }
    add_item(ITEM_HEADING, "Add a server")->heading = 1;
    UiItem *item = add_item(ITEM_PLAIN, "Manual");
    item->description = "Type its name, URL and digest key";
    item = add_item(ITEM_PLAIN, "Autodiscover");
    item->description = "Type its address: the server tells the rest";
    static const UiHint hints[] = {
        {UI_GLYPH_DPAD, "Choose"}, {UI_GLYPH_CONFIRM, "Edit"}, {UI_GLYPH_TRIANGLE, "Delete"}, {UI_GLYPH_BACK, "Back"}};
    s->hints = hints;
    s->hint_count = 4;
}

static void build_server(UiScreen *s)
{
    s->title = editing_index < 0 ? "New server" : "Edit server";
    const char *problem = pw_server_problem(&editing);
    if (problem && editing.url[0])
    {
        s->note = "The plugin can't take this server yet";
        s->note_tone = UI_TONE_ORANGE;
    }
    else if (editing_index < 0 || server_changed())
    {
        s->note = "Not saved yet: ";
        s->note_glyph = UI_GLYPH_START;
        s->note_after = " saves the server";
        s->note_tone = UI_TONE_ORANGE;
    }
    UiItem *item = add_item(ITEM_PLAIN, "Name");
    item->value = editing.name[0] ? editing.name : "(from the URL)";
    item->description = "How the app shows it";
    item = add_item(ITEM_PLAIN, "Server URL");
    item->value = editing.url[0] ? editing.url : "(none)";
    item->description = "Where the games connect, such as http://lbp.example.com/lbp: up to 69 characters";
    item->description_tone = strlen(editing.url) > PW_SERVER_URL_MAX ? UI_TONE_ORANGE : UI_TONE_FADED;
    item = add_item(ITEM_PLAIN, "Resource URL");
    item->value = editing.resource_url[0] ? editing.resource_url : "(same as Server URL)";
    item->description = "Optional: where levels' resources come from, when not the server itself (http://)";
    // Its own problem alone: the resource URL checked without the others
    PwServer resource_only;
    memset(&resource_only, 0, sizeof(resource_only));
    pw_copy(resource_only.resource_url, sizeof(resource_only.resource_url), editing.resource_url);
    item->description_tone = pw_server_problem(&resource_only) ? UI_TONE_ORANGE : UI_TONE_FADED;
    item = add_item(ITEM_PLAIN, "Digest key");
    item->value = editing.digest_key[0] ? editing.digest_key : "(the game's)";
    item->description = "The server's digest key: up to 18 characters";
    item->description_tone = strlen(editing.digest_key) > PW_DIGEST_MAX ? UI_TONE_ORANGE : UI_TONE_FADED;
    static const UiHint hints[] = {
        {UI_GLYPH_DPAD, "Choose"},         {UI_GLYPH_CONFIRM, "Change"}, {UI_GLYPH_TRIANGLE, "Clear"},
        {UI_GLYPH_SELECT, "Autodiscover"}, {UI_GLYPH_START, "Save"},     {UI_GLYPH_BACK, "Back"}};
    s->hints = hints;
    s->hint_count = 6;
}

static UiScreen current;

// Up or down a selectable item, over headings
static void move_selection(int step)
{
    int at = (int)selected[screen];
    do
        at += step;
    while (at >= 0 && at < (int)item_count && items[at].heading);
    if (at >= 0 && at < (int)item_count)
        selected[screen] = (unsigned)at;
}

const UiScreen *app_build(void)
{
    memset(&current, 0, sizeof(current));
    item_count = 0;
    text_count = 0;
    switch (screen)
    {
    case SCREEN_HOME:
        build_home(&current);
        break;
    case SCREEN_SETTINGS:
        build_settings(&current);
        break;
    case SCREEN_SERVERS:
        build_servers(&current);
        break;
    case SCREEN_SERVER:
        build_server(&current);
        break;
    }
    if (selected[screen] >= item_count)
        selected[screen] = item_count ? item_count - 1 : 0;
    // Never on a heading (the list may have changed under the selection)
    while (selected[screen] + 1 < item_count && items[selected[screen]].heading)
        selected[screen]++;
    current.items = items;
    current.count = item_count;
    current.selected = selected[screen];

    if (popup.open)
    {
        static const UiHint question[] = {{UI_GLYPH_CONFIRM, "Yes"}, {UI_GLYPH_BACK, "No"}};
        static const UiHint info[] = {{UI_GLYPH_CONFIRM, "OK"}};
        current.popup_title = popup.title;
        current.popup_text = popup.text;
        current.popup_hints = popup.confirm ? question : info;
        current.popup_hint_count = popup.waiting ? 0 : popup.confirm ? 2 : 1;
    }
    return &current;
}

// 1 when a value was entered, 0 when the keyboard was closed without one
static int keyboard(const char *title, char *value, size_t size, size_t max, SysKeyboard kind)
{
    char typed[PW_URL_SIZE];
    int entered = sys_keyboard(title, value, kind, max, typed, sizeof(typed), app_present);
    // The button that closed the keyboard is still down: it isn't a press for the screen under it
    app_keys_resync();
    if (entered)
    {
        // No spaces around it: a pasted URL or key often has some
        char *start = typed;
        while (*start == ' ')
            start++;
        size_t n = strlen(start);
        while (n && start[n - 1] == ' ')
            start[--n] = '\0';
        pw_copy(value, size, start);
    }
    return entered;
}

static void random_key(char *out, size_t length)
{
    // No look-alikes (0/O, 1/l/I): it's read out to friends
    static const char letters[] = "abcdefghjkmnpqrstuvwxyz23456789";
    unsigned char bytes[32];
    if (length > sizeof(bytes))
        length = sizeof(bytes);
    sys_random(bytes, length);
    for (size_t i = 0; i < length; i++)
        out[i] = letters[bytes[i] % (sizeof(letters) - 1)];
    out[length] = '\0';
}

static void draft_server_step(int step)
{
    int index = pw_servers_find(&servers, draft.server_url);
    // -1 is None; a URL that isn't saved counts as None too
    int next = index + step;
    if (next >= -1 && next < (int)servers.count)
        pw_config_use_server(&draft, next < 0 ? NULL : &servers.items[next]);
}

// The draft written for the plugin
static void apply_settings(void)
{
    if (draft_mode == LOBBY_ON && !draft_key[0])
    {
        tell("No password", "Type the lobby password (select Password), or choose Random.");
        return;
    }
    const char *problem;
    if (save_game_config(settings_game, &draft, &problem) < 0)
    {
        tell("Couldn't apply", problem);
        return;
    }
    int on = draft.server_url[0] != 0;
    if (plugin_state == SYS_PLUGIN_MISSING)
        tell("Applied", "Patchwork isn't installed yet: choose Install plugin on the main screen, then patch the "
                        "game here.");
    else
        tell("Applied", on ? "Start LittleBigPlanet (quit it first if it's running) to connect to the server."
                           : "Start LittleBigPlanet (quit it first if it's running): it keeps its own server, with "
                             "Patchwork's fixes.");
}

static void leave_settings(void)
{
    screen = SCREEN_HOME;
}

static void open_game(SysGame *game);

// A game's screen (its index in games), with its settings: a game not set up yet starts from
// patchwork.toml's
static void open_settings(unsigned game)
{
    settings_game = game;
    draft = game_config_state[game] == CONFIG_READ ? game_config[game] : config;
    pw_copy(draft_key, sizeof(draft_key), draft.join_key);
    draft_mode = config_lobby_mode(&draft);
    screen = SCREEN_SETTINGS;
}

static void settings_input(unsigned keys)
{
    ItemKind kind = item_kind[selected[SCREEN_SETTINGS]];
    int step = keys & KEY_LEFT ? -1 : keys & KEY_RIGHT ? 1 : 0;
    if (keys & KEY_BACK)
    {
        if (draft_changed())
            ask("Discard the changes?", "They haven't been applied: START applies them.", leave_settings);
        else
            leave_settings();
        return;
    }
    if (keys & KEY_START)
    {
        if (draft_changed())
            apply_settings();
        return;
    }
    if (kind == ITEM_EBOOT && keys & KEY_CONFIRM)
    {
        open_game(&games[settings_game]);
        return;
    }
    if (kind == ITEM_SERVER && step)
        draft_server_step(step);
    else if (kind == ITEM_LOBBY && step)
    {
        int next = (int)draft_mode + step;
        if (next >= LOBBY_OFF && next <= LOBBY_ON)
            set_lobby_mode((LobbyMode)next);
    }
    else if (kind == ITEM_PASSWORD && keys & KEY_CONFIRM)
    {
        keyboard("Lobby password: the same for everyone who plays together", draft_key, sizeof(draft_key), 64,
                 SYS_KEYBOARD_TEXT);
        set_lobby_mode(LOBBY_ON);
    }
    else if (kind == ITEM_UPDATES && ((step < 0 && draft.enable_updates) || (step > 0 && !draft.enable_updates)))
        draft.enable_updates = step > 0;
    if (keys & KEY_SQUARE)
    {
        random_key(draft_key, 12);
        set_lobby_mode(LOBBY_ON);
        // On Password, which the lobby password being On shows
        app_build();
        for (unsigned i = 0; i < item_count; i++)
            if (item_kind[i] == ITEM_PASSWORD)
                selected[SCREEN_SETTINGS] = i;
    }
}

// Asks for a server's address and what its /autodiscover says about it, into found (name, URL and
// digest key; the resource URL is left as it is). 0 when it answered; otherwise it said why not
static int autodiscover(PwServer *found, int *moved, int *digest_given)
{
    static char address[PW_URL_SIZE];
    if (!address[0] || found->url[0])
        pw_copy(address, sizeof(address), found->url[0] ? found->url : "https://");
    if (!keyboard("Server address, such as https://lbp.example.com", address, sizeof(address), sizeof(address) - 1,
                  SYS_KEYBOARD_URL) ||
        !address[0] || strcmp(address, "https://") == 0)
        return -1;
    char urls[2][PW_URL_SIZE];
    int count = pw_autodiscover_urls(address, urls);
    // Shown while the PS3 waits for the server
    tell("Autodiscover", "Asking the server...");
    popup.waiting = 1;
    app_present();
    static char reply[4096];
    char error[160] = "";
    PwAutodiscover answer;
    int got = -1;
    for (int i = 0; i < count && got < 0; i++)
        if (sys_http_get(urls[i], reply, sizeof(reply), error, sizeof(error)) == 0)
        {
            got = pw_autodiscover_parse(reply, urls[i], &answer);
            if (got < 0)
                snprintf(error, sizeof(error), "The server answered, but not with AutoDiscover.");
        }
    popup.open = 0;
    popup.waiting = 0;
    if (got < 0)
    {
        tell("Autodiscover didn't work", error[0] ? error : "The server didn't answer.");
        return -1;
    }
    if (answer.brand[0])
        pw_copy(found->name, sizeof(found->name), answer.brand);
    else
        pw_url_host(answer.url, found->name, sizeof(found->name));
    pw_copy(found->url, sizeof(found->url), answer.url);
    pw_copy(found->digest_key, sizeof(found->digest_key), answer.digest_key);
    *moved = answer.moved;
    *digest_given = answer.digest_given;
    return 0;
}

// Says what Autodiscover filled in, to check before saving
static void autodiscover_found(const PwServer *found, int moved, int digest_given)
{
    static char text[1024];
    char digest[PW_KEY_SIZE + 48];
    if (!found->digest_key[0])
        snprintf(digest, sizeof(digest), "the game's own");
    else
        snprintf(digest, sizeof(digest), "%s (%s)", found->digest_key,
                 digest_given ? "the server gave it" : "the server asks for it");
    const char *problem = pw_server_problem(found);
    snprintf(text, sizeof(text),
             "The server answered. These are filled in:\n"
             "\n"
             "- Name: %s\n"
             "- Server URL: %s%s\n"
             "- Digest key: %s\n"
             "\n"
             "%s%s%s",
             found->name, found->url, moved ? " (the server gave its local address: moved onto the one you typed)" : "",
             digest, problem ? problem : "", problem ? " " : "",
             strncmp(found->url, "https://", 8) == 0
                 ? "PS3 games reach most servers over plain HTTP: if the games don't connect, change https:// to "
                   "http://. Then press START to save the server."
                 : "Check them, then press START to save the server.");
    tell("Server found", text);
}

static void open_server(int index)
{
    editing_index = index;
    if (index >= 0)
        editing = servers.items[index];
    else
    {
        memset(&editing, 0, sizeof(editing));
        // What Refresh's servers expect: most custom servers are Refresh's
        pw_copy(editing.digest_key, sizeof(editing.digest_key), "CustomServerDigest");
    }
    selected[SCREEN_SERVER] = 1;
    screen = SCREEN_SERVER;
}

static int pending_delete;

static void delete_server(void)
{
    if (pending_delete < 0 || pending_delete >= (int)servers.count)
        return;
    for (unsigned i = (unsigned)pending_delete; i + 1 < servers.count; i++)
        servers.items[i] = servers.items[i + 1];
    servers.count--;
    save_servers();
}

static void servers_input(unsigned keys)
{
    unsigned item = selected[SCREEN_SERVERS];
    if (keys & KEY_BACK)
        screen = SCREEN_HOME;
    else if (keys & KEY_CONFIRM)
    {
        // The servers, then the heading, Manual and Autodiscover
        if (item < servers.count)
            open_server((int)item);
        else if (item == servers.count)
            return;
        else if (servers.count >= PW_MAX_SERVERS)
            tell("The list is full", "Delete a server to add another.");
        else if (item == servers.count + 1)
            open_server(-1);
        else
        {
            PwServer found;
            int moved = 0, digest_given = 0;
            memset(&found, 0, sizeof(found));
            if (autodiscover(&found, &moved, &digest_given) == 0)
            {
                open_server(-1);
                editing = found;
                autodiscover_found(&found, moved, digest_given);
            }
        }
    }
    else if (keys & KEY_TRIANGLE && item < servers.count)
    {
        static char text[200];
        pending_delete = (int)item;
        snprintf(text, sizeof(text),
                 "%s goes from the list. The games keep connecting to it until you choose another on their screens.",
                 servers.items[item].name);
        ask("Delete this server?", text, delete_server);
    }
}

// The server saved as edited, and the plugin moved over to what it is now when it used it
// 0 when saved; otherwise it says why not
static int save_server(void)
{
    if (!editing.url[0])
    {
        tell("No server URL", "Type the URL the games connect to, such as http://lbp.example.com/lbp.");
        return -1;
    }
    // Trailing /, which the game would double
    size_t n = strlen(editing.url);
    while (n > 1 && editing.url[n - 1] == '/')
        editing.url[--n] = '\0';
    const char *problem = pw_server_problem(&editing);
    if (problem)
    {
        tell("The plugin can't take this server", problem);
        return -1;
    }
    if (!editing.name[0])
        pw_url_host(editing.url, editing.name, sizeof(editing.name));
    char old_url[PW_URL_SIZE] = "";
    if (editing_index >= 0)
    {
        pw_copy(old_url, sizeof(old_url), servers.items[editing_index].url);
        servers.items[editing_index] = editing;
    }
    else
    {
        if (pw_servers_find(&servers, editing.url) >= 0)
        {
            tell("Already saved", "A server with that URL is in the list.");
            return -1;
        }
        servers.items[servers.count++] = editing;
    }
    save_servers();
    // The games that use it get the server as it is now
    for (unsigned i = 0; old_url[0] && i < sizeof(games) / sizeof(games[0]); i++)
        if (game_config_state[i] == CONFIG_READ && strcmp(game_config[i].server_url, old_url) == 0)
        {
            PwConfig moved = game_config[i];
            pw_config_use_server(&moved, &editing);
            if (save_game_config(i, &moved, &problem) < 0)
                tell("Saved, but not applied", problem);
        }
    return 0;
}

static void server_input(unsigned keys)
{
    unsigned item = selected[SCREEN_SERVER];
    // Back leaves it as it was saved; START saves it, and goes back
    if (keys & KEY_BACK)
    {
        screen = SCREEN_SERVERS;
        return;
    }
    if (keys & KEY_SELECT)
    {
        PwServer found = editing;
        int moved = 0, digest_given = 0;
        if (autodiscover(&found, &moved, &digest_given) == 0)
        {
            pw_copy(editing.name, sizeof(editing.name), found.name);
            pw_copy(editing.url, sizeof(editing.url), found.url);
            pw_copy(editing.digest_key, sizeof(editing.digest_key), found.digest_key);
            autodiscover_found(&editing, moved, digest_given);
        }
        return;
    }
    if (keys & KEY_START)
    {
        if (save_server() < 0)
            return;
        screen = SCREEN_SERVERS;
        if (editing_index < 0 && servers.count)
            selected[SCREEN_SERVERS] = servers.count - 1;
        return;
    }
    char *fields[] = {editing.name, editing.url, editing.resource_url, editing.digest_key};
    size_t sizes[] = {sizeof(editing.name), sizeof(editing.url), sizeof(editing.resource_url), sizeof(editing.digest_key)};
    // What the plugin takes: the keyboard stops there
    size_t limits[] = {sizeof(editing.name) - 1, PW_SERVER_URL_MAX, PW_RESOURCE_URL_MAX + 1, PW_DIGEST_MAX};
    static const char *const titles[] = {"Server name", "Server URL (up to 69 characters)",
                                         "Resource URL (optional, http://)", "Digest key (up to 18 characters)"};
    if (keys & KEY_CONFIRM && item < 4)
    {
        if (item == 1 && !editing.url[0])
            pw_copy(editing.url, sizeof(editing.url), "http://");
        keyboard(titles[item], fields[item], sizes[item], limits[item],
                 item == 1 || item == 2 ? SYS_KEYBOARD_URL : SYS_KEYBOARD_TEXT);
        if (item == 1 && strcmp(editing.url, "http://") == 0)
            editing.url[0] = '\0';
    }
    else if (keys & KEY_TRIANGLE && item < 4)
        fields[item][0] = '\0';
}

// The game whose popup is open, for its Patch or Restore
static SysGame *chosen_game;

// Shown while it patches, step by step
static void patch_progress(const char *step)
{
    pw_copy(popup.text, sizeof(popup.text), step);
    popup.open = 1;
    popup.waiting = 1;
    app_present();
}

static void patch_game(void)
{
    SysGame *game = chosen_game;
    static char title[96];
    game_name(game, title, sizeof(title));
    // The EBOOT loads the plugin: it's installed first, when it isn't this app's
    if (plugin_state != SYS_PLUGIN_CURRENT)
    {
        if (sys_plugin_copy() < 0)
        {
            tell("Couldn't patch", "The plugin couldn't be installed: /dev_hdd0/plugins/patchwork.sprx couldn't be "
                                   "written.");
            return;
        }
        plugin_state = SYS_PLUGIN_CURRENT;
    }
    // The plugin needs the game's config: one not set up yet gets the settings its screen starts from
    const char *problem = NULL;
    unsigned index = (unsigned)(game - games);
    if (game_config_state[index] != CONFIG_READ && save_game_config(index, &config, &problem) < 0)
    {
        tell("Couldn't patch", problem);
        return;
    }
    if (index == settings_game && !draft_changed())
        open_settings(index);
    pw_copy(popup.title, sizeof(popup.title), title);
    popup.confirm = NULL;
    static char error[256];
    int rc = sys_eboot_patch(game, patch_progress, error, sizeof(error));
    popup.open = 0;
    popup.waiting = 0;
    sys_game_read(game->title, game);
    if (rc < 0)
    {
        tell("Couldn't patch", error);
        return;
    }
    static char text[512];
    snprintf(text, sizeof(text),
             "%s loads Patchwork from its next start (quit it first if it's running): \"Patchwork %s Loaded\" "
             "shows as it starts.%s",
             title, PATCHWORK_APP_VERSION,
             game_config[index].server_url[0] ? "" : "\n\nChoose the server it connects to here.");
    tell("Patched", text);
}

static void restore_game(void)
{
    static char error[256];
    if (sys_eboot_restore(chosen_game, error, sizeof(error)) < 0)
        tell("Couldn't restore", error);
    else
        tell("Restored", "The game's own EBOOT is back: it starts without Patchwork.");
    sys_game_read(chosen_game->title, chosen_game);
}

static void open_game(SysGame *game)
{
    static char title[96], text[1024];
    chosen_game = game;
    game_name(game, title, sizeof(title));
    const char *kind = game->on_hdd ? (game->updated ? "disc game, its update installed" : "digital")
                                    : "disc, no update installed";
    char version[128];
    if (!game->version[0])
        snprintf(version, sizeof(version), "unknown: Patchwork patches %s", pw_supported_version(game->title));
    else if (game_supported(game))
        snprintf(version, sizeof(version), "%s, the build Patchwork patches", game->version);
    else
        snprintf(version, sizeof(version), "%s: Patchwork patches %s only. Update the game first", game->version,
                 pw_supported_version(game->title));
    int n = snprintf(text, sizeof(text), "- Title ID: %s (%s)\n- Version: %s\n\n", game->title->title_id, kind,
                     version);
    char *rest = text + n;
    size_t left = sizeof(text) - (size_t)n;
    switch (game->eboot)
    {
    case SYS_EBOOT_PATCHED:
        snprintf(rest, left, "Patched: it loads Patchwork, with the settings on this screen.\n\n"
                             "Restore the game's own EBOOT? It then starts without Patchwork.");
        ask(title, text, restore_game);
        return;
    case SYS_EBOOT_NONE:
        snprintf(rest, left, "Its EBOOT is on the disc, which can't be patched: install the game's latest update, "
                             "then patch it here.");
        break;
    default:
        if (!game_supported(game))
        {
            snprintf(rest, left, "Not patched: update the game to %s first.", pw_supported_version(game->title));
            break;
        }
        snprintf(rest, left, "Not patched yet. Patch its EBOOT, to load Patchwork? It takes about 10 seconds; the "
                             "game's own EBOOT is kept, to restore it.");
        ask(title, text, patch_game);
        return;
    }
    tell(title, text);
}

// Back does nothing here: the app is quit with the PS button, as any other
static void home_input(unsigned keys)
{
    unsigned item = selected[SCREEN_HOME];
    if (!(keys & KEY_CONFIRM) || item >= item_count)
        return;
    switch (item_kind[item])
    {
    case ITEM_INSTALL:
        install_plugin();
        break;
    case ITEM_SERVERS:
        screen = SCREEN_SERVERS;
        break;
    case ITEM_GAME:
        open_settings(item_game[item]);
        selected[SCREEN_SETTINGS] = 0;
        break;
    default:
        break;
    }
}

void app_input(unsigned keys)
{
    if (!keys)
        return;
    if (popup.open)
    {
        if (popup.waiting)
            return;
        if (keys & KEY_CONFIRM)
        {
            popup.open = 0;
            if (popup.confirm)
                popup.confirm();
        }
        else if (keys & KEY_BACK)
            popup.open = 0;
        return;
    }
    // The items as they are now, for the keys to act on
    app_build();
    if (keys & (KEY_UP | KEY_DOWN))
        move_selection(keys & KEY_UP ? -1 : 1);
    switch (screen)
    {
    case SCREEN_HOME:
        home_input(keys);
        break;
    case SCREEN_SETTINGS:
        settings_input(keys);
        break;
    case SCREEN_SERVERS:
        servers_input(keys);
        break;
    case SCREEN_SERVER:
        server_input(keys);
        break;
    }
}
