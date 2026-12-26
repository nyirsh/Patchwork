// What the Patchwork app reads and writes, in plain C with no PS3 calls, so tests/run.sh can test it
// on a computer: the plugin's patchwork.toml, the saved servers, the games' PARAM.SFO and AutoDiscover.
// The same as the Vita app's model (Patchwork-Vita/app/src/model.c), but for the PS3 plugin, which has
// one config for every game instead of one per game
#ifndef PATCHWORK_APP_MODEL_H
#define PATCHWORK_APP_MODEL_H

#include <stddef.h>

// Where Refresher's patched EBOOTs load the plugin from (SPRXPatcher's path), and the plugin's config
// (src/globals.h's MAIN_CONFIG_PATH)
#define PW_PLUGIN_PATH "/dev_hdd0/plugins/patchwork.sprx"
#define PW_CONFIG_DIR "/dev_hdd0/plugins/patchwork"
#define PW_CONFIG_PATH PW_CONFIG_DIR "/patchwork.toml"
// A game's own, which the plugin reads instead when it's there: "<title ID>.toml" (src/prx.c)
#define PW_GAME_CONFIG_FORMAT PW_CONFIG_DIR "/%s.toml"

// What the plugin takes (src/globals.h, src/offsets.h, src/prx.c): a longer value it refuses, with an
// error at the game's start, and the game keeps its own
#define PW_CONFIG_MAX_SIZE 1023 // CONFIG_MAX_SIZE
#define PW_SERVER_URL_MAX 69    // LBP_PS3_PROD_URL_LENGTH - 1
#define PW_RESOURCE_URL_MAX 69  // sizeof(ResourceURL) - 1
#define PW_DIGEST_MAX 18        // LBP_DIGEST_LENGTH

#define PW_URL_SIZE 256
#define PW_NAME_SIZE 64
#define PW_KEY_SIZE 128
#define PW_MAX_SERVERS 32

typedef struct
{
    const char *title_id;
    // 1, 2 or 3
    int series;
    const char *region;
    // "Game of the Year", "Digital"; "" for a standard disc
    const char *edition;
} PwTitle;

// Every release of LittleBigPlanet on the PS3, as Patchwork's README lists them
extern const PwTitle PW_TITLES[];
extern const unsigned PW_TITLE_COUNT;

// The release with that title ID, or NULL
const PwTitle *pw_title_find(const char *title_id);
// "LittleBigPlanet 2"
const char *pw_series_name(int series);
// The build Patchwork patches for that release ("01.33"): the last update of its game, Japan's
// LittleBigPlanet 3 aside (01.21)
const char *pw_supported_version(const PwTitle *title);
// 1 when Patchwork patches the release at that version (APP_VER, "01.33")
int pw_build_supported(const PwTitle *title, const char *version);

typedef struct
{
    char name[PW_NAME_SIZE];
    char url[PW_URL_SIZE];
    // Where resources come from; empty for the server itself
    char resource_url[PW_URL_SIZE];
    char digest_key[PW_KEY_SIZE];
} PwServer;

typedef struct
{
    PwServer items[PW_MAX_SERVERS];
    unsigned count;
} PwServerList;

// servers.toml's text into list (emptied first): how many servers it read
unsigned pw_servers_parse(const char *text, PwServerList *list);
// list as servers.toml's text into out (size bytes): its length, or -1 when it doesn't fit
int pw_servers_format(const PwServerList *list, char *out, size_t size);
// The server whose url is url (trailing / ignored), or -1
int pw_servers_find(const PwServerList *list, const char *url);
// A server's name from its URL: its host ("lbp.example.com")
void pw_url_host(const char *url, char *out, size_t size);
// What the plugin would refuse in server (a URL or digest key too long, a resource URL without
// http://), as a sentence; NULL when it takes it
const char *pw_server_problem(const PwServer *server);

typedef struct
{
    // Empty: the game keeps talking to its own servers (the plugin's fixes still apply)
    char server_url[PW_URL_SIZE];
    char resource_url[PW_URL_SIZE];
    char digest_key[PW_KEY_SIZE];
    char join_key[PW_KEY_SIZE];
    int enable_join_key;
    // [updates] enable_updates: the plugin asks GitHub for a newer release at the game's start
    int enable_updates;
} PwConfig;

// A config for a console with none yet: no server, a random lobby password, the update check on
void pw_config_default(PwConfig *config);

typedef enum
{
    PW_CONFIG_OK,
    // Over PW_CONFIG_MAX_SIZE bytes: the plugin reads none of it
    PW_CONFIG_TOO_BIG,
    // Not TOML the plugin reads: it reads none of it
    PW_CONFIG_INVALID,
} PwConfigResult;

// patchwork.toml's text into config, read as the plugin reads it (with its own parser, src/toml), from
// the plugin's defaults: a missing enable_join_key is off, a missing enable_updates on. When the plugin
// would read none of it, config holds those defaults and error says why ("line 3: ...")
PwConfigResult pw_config_parse(const char *text, PwConfig *config, char *error, size_t error_size);
// config as patchwork.toml's text: its length, or -1 when it doesn't fit size or the plugin's
// PW_CONFIG_MAX_SIZE
int pw_config_format(const PwConfig *config, char *out, size_t size);
// The config set to use server (NULL for none), keeping its join key
void pw_config_use_server(PwConfig *config, const PwServer *server);
// What the plugin would refuse in config, as a sentence; NULL when it takes all of it
const char *pw_config_problem(const PwConfig *config);

// The string value of key (such as "APP_VER") in a PARAM.SFO (size bytes) into out: 0, or -1 when it
// isn't there
int pw_sfo_string(const unsigned char *sfo, size_t size, const char *key, char *out, size_t out_size);

// An encrypted EBOOT.BIN's NPDRM header (its control info of type 3): what re-encrypting it needs
#define PW_NPD_LICENSE_NETWORK 1
#define PW_NPD_LICENSE_LOCAL 2
#define PW_NPD_LICENSE_FREE 3
typedef struct
{
    // UP9000-BCUS98148_00-GLBPPATCH0000001
    char content_id[0x31];
    // PW_NPD_LICENSE_*: a free one needs no licence file to decrypt
    unsigned license;
} PwNpd;

// The start of a SELF (size bytes, its header and control infos: the first 4 KB do) read for its NPDRM
// header: 1 with npd set when it has one (a digital game's EBOOT, or a disc game's update), 0 when it
// has none (a disc's EBOOT), -1 when it isn't a SELF (a decrypted ELF, or not an EBOOT)
int pw_self_npd(const unsigned char *self, size_t size, PwNpd *npd);

// FNV-1a over size bytes, carried on from hash (start with PW_FNV_START): what marks an EBOOT as the
// one the app patched
#define PW_FNV_START 2166136261u
unsigned long pw_fnv1a(unsigned long hash, const void *data, size_t size);

// src into dst (size bytes), cut short when it doesn't fit, always terminated
void pw_copy(char *dst, size_t size, const char *src);

// AutoDiscover (Bunkum's /autodiscover, which Refresh serves): what a server says about itself
typedef struct
{
    char brand[PW_NAME_SIZE];
    char url[PW_URL_SIZE];
    int custom_digest; // it takes only the digest key CustomServerDigest
    int moved;         // its URL was on its own machine, moved onto the host asked
    char digest_key[PW_KEY_SIZE];
    int digest_given; // digest_key is the one it gave in digestKeys
} PwAutodiscover;

// The addresses to ask, from what the user typed (lbp.example.com, https://lbp.example.com/lbp):
// <typed>/autodiscover, then, when it has a path, <its scheme and host>/autodiscover. https:// is
// added when it has no scheme. Returns how many, at most 2
int pw_autodiscover_urls(const char *typed, char out[2][PW_URL_SIZE]);

// Reads an /autodiscover reply into found; 0 when it has a URL. A URL on the server's own machine
// (127.0.0.1, localhost: the server's external URL left at its default) is moved onto the host
// asked, asked_url, keeping its path
int pw_autodiscover_parse(const char *json, const char *asked_url, PwAutodiscover *found);

#endif
