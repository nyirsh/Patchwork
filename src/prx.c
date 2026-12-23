#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/prx.h>
#include <sys/sys_time.h>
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

    char *update_server_url;
    int enable_updates;
} PatchworkConfigOptions;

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
        sys_time_sec_t sec = 0;
        sys_time_nsec_t nsec = 0;
        sys_time_get_current_time(&sec, &nsec);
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

    // After InitLogger: it empties the log file, and nothing reaches the file before it
    PatchworkLaunchArgs *launch_args = NULL;
    if (args > 0 && argp)
    {
        launch_args = argp;
        LogLn("PRX was reloaded from PRX ID: %d", launch_args->old_process);
        INFO_DIALOG("Patchwork has been updated to version " STR(PATCHWORK_VERSION_MAJOR) "." STR(PATCHWORK_VERSION_MINOR));
    }

    char toml_buf[CONFIG_BUF_SIZE];
    PatchworkConfigOptions options = {};

    int read_result = ReadFile(MAIN_CONFIG_PATH, toml_buf, sizeof(toml_buf));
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
            {CONFIG_SECTION_UPDATES, "update_server", TOML_STRING, &options.update_server_url},
            {CONFIG_SECTION_UPDATES, "enable_updates", TOML_BOOL, &options.enable_updates},
        };

        TOMLError error;
        if (TOMLParse(toml_buf, keys, sizeof(keys) / sizeof(keys[0]), &error) != TOML_OK)
        {
            LogLn("Config parse error on line %d: %s", error.line, error.message);
            // The lines before the error may have been applied: treat the whole config as unread
            memset(&options, 0, sizeof(options));
            success = 0;
        }
        else
        {
            LogLn("Parsed config file");
        }
    }

    if (success)
    {
        if (launch_args && !launch_args->updated)
            if (options.enable_updates && options.update_server_url)
                if (TryUpdateAndInstall(options.update_server_url))
                    TryRestartModule();
    }
    else
    {
        LogLn("Failed to read config file, options are unset");
        if (read_result == READ_FILE_TOO_BIG)
            ERROR_DIALOG("The Patchwork configuration is too big: it can be at most " STR(CONFIG_MAX_SIZE) " bytes. Shorten or remove its comments.");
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

        char *msg_buf = __builtin_alloca(sizeof(SUCCESS_MESSAGE_WITHOUT_PW));

        if (options.enable_join_key)
        {
            if (!join_key_randomized)
            {
                strcpy(msg_buf, SUCCESS_MESSAGE_WITH_PW);
            }
            else
            {
                strcpy(msg_buf, SUCCESS_MESSAGE_RANDOM_PW);
            }
        }
        else
        {
            strcpy(msg_buf, SUCCESS_MESSAGE_WITHOUT_PW);
        }

        ReplaceNext(msg_buf, 'X', game_digit);
        WriteFile("/dev_hdd0/tmp/wm_request", msg_buf, strlen(msg_buf));

        ApplyGamePatches(patches, patch_count);
    }

    // Exit
    DestroyLogger();
    UnloadAllModules();

    return SYS_PRX_NO_RESIDENT;
}
