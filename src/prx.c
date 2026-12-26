#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/prx.h>
#include <sys/lv2_syscall.h>
#include <sys/random_number.h>
#include <sys/memory.h>

#include <cell/hash/libsha256.h>
#include <cell/sysmodule.h>

#include "hooks/hooks.h"
#include "hooks/patches.h"
#include "hooks/script-block.h"

#include "tools/printf.h"
#include "tools/util.h"
#include "tools/modules.h"
#include "tools/fs.h"
#include "offsets.h"
#include "update.h"
#include "globals.h"

#include "toml/toml.h"

SYS_MODULE_INFO(PatchworkLBP, 0, PATCHWORK_VERSION_MAJOR, PATCHWORK_VERSION_MINOR);
SYS_MODULE_START(start);

typedef struct PatchworkConfigOptions
{
    char *server_url;
    char *resource_url;
    char *join_key;
    char *digest_key;
    int enable_join_key;

    int check_for_updates;
} PatchworkConfigOptions;

// The Sony SDK's sys_time_get_current_time(), which PS3DK doesn't have: system call 145
static int GetCurrentTime(uint64_t *sec, uint64_t *nsec)
{
    lv2syscall2(145, (uintptr_t)sec, (uintptr_t)nsec);
    return_to_user_prog(int);
}

// The running game's title ID ("BCUS98148"), into id (10 bytes): system call 30,
// sys_process_get_paramsfo, as Sony's own libssl reads it, puts it one byte into its 64. 0, or -1
static int GetTitleId(char id[10])
{
    static unsigned char sfo[0x40] __attribute__((aligned(16)));
    memset(sfo, 0, sizeof(sfo));
    id[0] = '\0';
    lv2syscall1(30, (uintptr_t)sfo);
    if ((int)p1 != 0)
        return -1;
    memcpy(id, sfo + 1, 9);
    id[9] = '\0';
    // Nine letters and digits: anything else isn't one
    for (int i = 0; i < 9; i++)
        if (!((id[i] >= 'A' && id[i] <= 'Z') || (id[i] >= '0' && id[i] <= '9')))
        {
            id[0] = '\0';
            return -1;
        }
    return 0;
}

// Fills hash_buf (32 bytes) with the key lobbies are encrypted with: the join key's SHA-256, or random
// bytes when there's no join key, so the lobby can't be joined. Returns 1 when it's random.
int CopyHashedJoinKey(unsigned char *hash_buf, char *join_key)
{
    if (join_key)
        join_key = TrimEnd(join_key);

    if (join_key && join_key[0] != '\0')
    {
        // Hash the lobby password so we get an unrecoverable string of a fixed length
        cellSha256Digest(join_key, strlen(join_key), hash_buf);
        return 0;
    }

    // No join key, or an empty one: an empty one would hash to the same key for everyone
    if (sys_get_random_number(hash_buf, CELL_SHA256_DIGEST_SIZE) != CELL_OK)
    {
        // Not as unguessable, but still unlike anyone else's
        LogLn("Couldn't get random bytes for the join key, using the time");
        uint64_t sec = 0;
        uint64_t nsec = 0;
        GetCurrentTime(&sec, &nsec);
        uint64_t combined_time = nsec + sec;
        cellSha256Digest(&combined_time, sizeof(uint64_t), hash_buf);
    }
    return 1;
}

int start(size_t args, void *argp)
{
    LoadAllModules();
    InitLogger();
    LogLn("Patchwork " MAJOR_STR "." MINOR_STR " starting");

    char toml_buf[CONFIG_BUF_SIZE];
    PatchworkConfigOptions options = {};
    options.check_for_updates = 1; // On unless the config turns it off

    // The game's own config, and nothing else: a game the app hasn't set up gets none
    char title_id[10], config_path[64];
    int read_result = 0;
    if (GetTitleId(title_id) == 0)
    {
        Snprintf(config_path, sizeof(config_path), CONFIG_DIR "/%s.toml", title_id);
        read_result = ReadFile(config_path, toml_buf, sizeof(toml_buf));
        LogLn("Title ID %s: %s", title_id, read_result != 0 ? "its config is there" : "no config");
    }
    else
        LogLn("Title ID not known: no config read");
    int success = read_result > 0;
    if (success)
    {
        // String values are left inside toml_buf, which lives until start() returns
        TOMLKey keys[] = {
            {CONFIG_SECTION_MAIN, "server_url", TOML_STRING, &options.server_url},
            {CONFIG_SECTION_MAIN, "resource_url", TOML_STRING, &options.resource_url},
            {CONFIG_SECTION_MAIN, "join_key", TOML_STRING, &options.join_key},
            {CONFIG_SECTION_MAIN, "digest_key", TOML_STRING, &options.digest_key},
            {CONFIG_SECTION_MAIN, "enable_join_key", TOML_BOOL, &options.enable_join_key},
            // Named for the old self-updater, which it replaced; its update_server is now ignored
            {CONFIG_SECTION_UPDATES, "enable_updates", TOML_BOOL, &options.check_for_updates},
        };

        TOMLError error;
        if (TOMLParse(toml_buf, keys, sizeof(keys) / sizeof(keys[0]), &error) != TOML_OK)
        {
            LogLn("Config parse error on line %d: %s", error.line, error.message);
            // The lines before the error may have been applied: treat the whole config as unread
            memset(&options, 0, sizeof(options));
            options.check_for_updates = 1;
            success = 0;
        }
        else
        {
            LogLn("Parsed config file");
        }
    }

    if (!success)
    {
        LogLn("Failed to read config file, options are unset");
        if (read_result == READ_FILE_TOO_BIG)
            ERROR_DIALOG("The Patchwork configuration is too big: it can be at most " STR(CONFIG_MAX_SIZE) " bytes. Shorten or remove its comments.");
        else if (read_result == 0)
            ERROR_DIALOG("This game has no Patchwork settings: choose them in the Patchwork app.");
        else
            ERROR_DIALOG("Failed to read the Patchwork configuration!");
    }

    // Update needed static patch pointers
    unsigned char join_key_hash[32];
    int join_key_randomized = 0;
    if (options.enable_join_key)
    {
        join_key_randomized = CopyHashedJoinKey(join_key_hash, options.join_key);
        NetworkKey = join_key_hash;
        LogLn("Setup join key");
    }

    // The patches copy a fixed number of bytes over the game's own strings, so a longer value
    // would be cut off: a broken URL or digest. Leave the game's own value in place instead.
    int too_long = 0;
    if (options.server_url)
    {
        char *url = TrimEnd(options.server_url);
        // Our 0 has to be among the bytes copied, as the game's strings go on past them
        if (strlen(url) < LBP_PS3_PROD_URL_LENGTH)
        {
            ServerURL = url;
            LogLn("Server URL: %s", ServerURL);
        }
        else
        {
            LogLn("Not patching the server URL: it's %d characters, and at most %d fit",
                  (int)strlen(url), LBP_PS3_PROD_URL_LENGTH - 1);
            too_long = 1;
        }
    }
    // Optional: where resources (/r/<hash>) are fetched from instead of server_url. An empty one counts
    // as unset, and a / at the end is removed, as the game adds "/r/<hash>"
    int resource_url_set = 0;
    if (options.resource_url)
    {
        char *url = TrimEnd(options.resource_url);
        size_t length = strlen(url);
        if (length > 0 && url[length - 1] == '/')
            url[--length] = '\0';

        if (length == 0)
            ; // unset
        else if (strncmp(url, "http://", strlen("http://")) != 0)
        {
            // LBP2 and LBP3 write "http://" themselves, in front of the host
            LogLn("Not using the resource URL: it has to start with http://");
            ERROR_DIALOG("The resource URL in the Patchwork configuration has to start with http://, and was not applied!");
        }
        // Formatted into a buffer the game sized for its own server, which is no longer than this
        else if (length < sizeof(ResourceURL))
        {
            strcpy(ResourceURL, url);
            resource_url_set = 1;
            LogLn("Resource URL: %s", ResourceURL);
        }
        else
        {
            LogLn("Not using the resource URL: it's %d characters, and at most %d fit",
                  (int)length, (int)sizeof(ResourceURL) - 1);
            too_long = 1;
        }
    }
    if (options.digest_key)
    {
        char *digest = TrimEnd(options.digest_key);
        // The game's digest is LBP_DIGEST_LENGTH characters, so its own 0 ends one that long
        if (strlen(digest) <= LBP_DIGEST_LENGTH)
        {
            ServerDigest = digest;
            // Not the key itself: the log can end up shared
            LogLn("Digest key set (%d characters)", (int)strlen(ServerDigest));
        }
        else
        {
            LogLn("Not patching the digest key: it's %d characters, and at most %d fit",
                  (int)strlen(digest), LBP_DIGEST_LENGTH);
            too_long = 1;
        }
    }
    if (too_long)
    {
        ERROR_DIALOG("A URL or the digest key in the Patchwork configuration is too long, and was not applied!");
    }

    // Init patch generics
    GamePatch *patches = NULL;
    size_t patch_count = 0;

    GameBuild build = GetLBPGameBuild();
    switch (build)
    {
    case BUILD_LBP1:
        patches = LBP1Patches;
        patch_count = LBP1PatchesCount;
        ScriptHookInstruction = RelativeBranch(LBP1ScriptHook, (void *)LBP1_RESOURCE_CHECK_OFFSET);
        if (resource_url_set) // LBP1 uses the whole URL, "http://" included
            SetResourceURLInstructions(LBP1_RESOURCE_URL_REGISTER, 0, 0, 0);
        break;
    case BUILD_LBP2:
        patches = LBP2Patches;
        patch_count = LBP2PatchesCount;
        NotificationEnableInstruction = 0x38000000; // li r0, 0
        ScriptHookInstruction = RelativeBranch(LBP2ScriptHook, (void *)LBP2_RESOURCE_CHECK_OFFSET);
        if (resource_url_set)
            SetResourceURLInstructions(LBP2_RESOURCE_URL_REGISTER, 1, LBP2_RESOURCE_URL_BRANCH_OFFSET,
                                       LBP2_RESOURCE_URL_FORMAT_OFFSET);
        break;
    case BUILD_LBP3:
        patches = LBP3Patches;
        patch_count = LBP3PatchesCount;
        NotificationEnableInstruction = 0x38600000; // li r3, 0
        ScriptHookInstruction = RelativeBranch(LBP3ScriptHook, (void *)LBP3_RESOURCE_CHECK_OFFSET);
        if (resource_url_set)
            SetResourceURLInstructions(LBP3_RESOURCE_URL_REGISTER, 1, LBP3_RESOURCE_URL_BRANCH_OFFSET,
                                       LBP3_RESOURCE_URL_FORMAT_OFFSET);
        break;
    case BUILD_LBP3_JP:
        patches = LBP3JPPatches;
        patch_count = LBP3JPPatchesCount;
        NotificationEnableInstruction = 0x38600000;
        ScriptHookInstruction = RelativeBranch(LBP3JPScriptHook, (void *)LBP3_JP_RESOURCE_CHECK_OFFSET);
        if (resource_url_set)
            SetResourceURLInstructions(LBP3_JP_RESOURCE_URL_REGISTER, 1, LBP3_JP_RESOURCE_URL_BRANCH_OFFSET,
                                       LBP3_JP_RESOURCE_URL_FORMAT_OFFSET);
        break;
    default:
        // TODO: Procedurally build a partial patch list by scanning memory for common values
        break;
    }

    if (!build)
    {
        ERROR_DIALOG("Failed to detect game, your online is not safe!");
    }
    else
    {
        // Which LittleBigPlanet this is, for the user agent and the popup
        char game_digit = '0' + GameSeries(build);

        LogLn("Selected patches for LBP%c%s", game_digit, build == BUILD_LBP3_JP ? " (JP)" : "");

        char user_agent[64];
        Snprintf(user_agent, sizeof(user_agent),
                 "PatchworkLBP%c %s.%s%s", game_digit, MAJOR_STR, MINOR_STR,
                 options.enable_join_key ? "" : " NK"); // NK = No Key, otherwise empty

        UserAgent = user_agent;

        LogLn("User agent: %s", UserAgent);

        // Before the popup, which mentions a newer release
        int new_major = 0, new_minor = 0;
        int new_release = 0;
        if (options.check_for_updates)
        {
            new_release = CheckForNewRelease(&new_major, &new_minor) == 1;
            if (new_release)
                LogLn("Patchwork %d.%d is available", new_major, new_minor);
        }
        else
        {
            LogLn("Update check is off");
        }

        // webMAN MOD shows this popup, URL-encoded
        const char *lobby_line = !options.enable_join_key ? "Lobby%20password%20is%20disabled"
                                 : join_key_randomized    ? "Lobby%20password%20has%20been%20randomized"
                                                          : "Lobby%20password%20has%20been%20set";
        char update_line[64] = "";
        if (new_release)
            Snprintf(update_line, sizeof(update_line), "%%0APatchwork%%20%d.%d%%20is%%20out%%20on%%20GitHub",
                     new_major, new_minor);

        char popup[256];
        Snprintf(popup, sizeof(popup), "/popup.ps3?Patchwork%%20%s.%s%%20Loaded%%20for%%20LBP%c%%0A%s%s&icon=8&snd=5",
                 MAJOR_STR, MINOR_STR, game_digit, lobby_line, update_line);
        WriteFile("/dev_hdd0/tmp/wm_request", popup, strlen(popup));

        ApplyGamePatches(patches, patch_count);
    }

    // Exit
    DestroyLogger();
    UnloadAllModules();

    return SYS_PRX_NO_RESIDENT;
}
