#include "patches.h"
#include "hooks.h"

char *ServerURL = NULL;
char *ServerDigest = NULL;
char *UserAgent = NULL;
unsigned char *NetworkKey = NULL;

uint32_t ScriptHookInstruction = 0;
uint32_t NotificationEnableInstruction = 0;
uint8_t LBP1PlaylistOverride = 1;

// Not in start()'s config buffer, like the other strings: the game reads it from here for as long as
// it runs. The plugin's memory stays in place after start() returns, as the script hooks rely on too.
char ResourceURL[LBP_PS3_PROD_URL_LENGTH] = {0};
// The instructions that point the game's resource URL function at ResourceURL. Each pointer stays
// NULL, and its instruction isn't patched, until SetResourceURLInstructions is called.
static uint32_t ResourceURLInstructions[3];
static uint32_t *ResourceURLHigh = NULL;
static uint32_t *ResourceURLLow = NULL;
static uint32_t *ResourceURLBranch = NULL;

GamePatch LBP1Patches[] = {
    {LBP1_NETWORK_KEY_OFFSET, &NetworkKey, LBP_NETWORK_KEY_SIZE, INDIRECT},
    {LBP1_USER_AGENT_OFFSET, &UserAgent, LBP_USER_AGENT_LENGTH, INDIRECT},
    {LBP1_HTTPS_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP1_HTTP_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP1_DIGEST_OFFSET, &ServerDigest, LBP_DIGEST_LENGTH, INDIRECT},
    {LBP1_PLAYLIST_OFFSET, &LBP1PlaylistOverride, sizeof(LBP1PlaylistOverride)},
    {LBP1_RESOURCE_CHECK_OFFSET, &ScriptHookInstruction, sizeof(ScriptHookInstruction)},
    {LBP1_FORCEJOIN_PATCH_OFFSET, LBP1ForceJoinPatch, LBP1_FORCEJOIN_PATCH_LENGTH},
    {LBP1_RESOURCE_URL_HIGH_OFFSET, &ResourceURLHigh, sizeof(uint32_t), INDIRECT},
    {LBP1_RESOURCE_URL_LOW_OFFSET, &ResourceURLLow, sizeof(uint32_t), INDIRECT},
};

GamePatch LBP2Patches[] = {
    {LBP2_NETWORK_KEY_OFFSET, &NetworkKey, LBP_NETWORK_KEY_SIZE, INDIRECT},
    {LBP2_USER_AGENT_OFFSET, &UserAgent, LBP_USER_AGENT_LENGTH, INDIRECT},
    {LBP2_HTTPS_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP2_HTTP_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP2_DIGEST_OFFSET, &ServerDigest, LBP_DIGEST_LENGTH, INDIRECT},
    {LBP2_NOTIFICATION_ENABLE_OFFSET, &NotificationEnableInstruction, sizeof(NotificationEnableInstruction)},
    {LBP2_RESOURCE_CHECK_OFFSET, &ScriptHookInstruction, sizeof(ScriptHookInstruction)},
    {LBP2_FORCEJOIN_PATCH_OFFSET, LBP2ForceJoinPatch, LBP2_FORCEJOIN_PATCH_LENGTH},
    {LBP2_RESOURCE_URL_HIGH_OFFSET, &ResourceURLHigh, sizeof(uint32_t), INDIRECT},
    {LBP2_RESOURCE_URL_LOW_OFFSET, &ResourceURLLow, sizeof(uint32_t), INDIRECT},
    {LBP2_RESOURCE_URL_BRANCH_OFFSET, &ResourceURLBranch, sizeof(uint32_t), INDIRECT},
};

GamePatch LBP3Patches[] = {
    {LBP3_NETWORK_KEY_OFFSET, &NetworkKey, LBP_NETWORK_KEY_SIZE, INDIRECT},
    {LBP3_USER_AGENT_OFFSET, &UserAgent, LBP_USER_AGENT_LENGTH, INDIRECT},
    {LBP3_HTTPS_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP3_HTTP_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP3_PRESENCE_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP3_LIVE_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP3_DIGEST_OFFSET, &ServerDigest, LBP_DIGEST_LENGTH, INDIRECT},
    {LBP3_NOTIFICATION_ENABLE_OFFSET, &NotificationEnableInstruction, sizeof(NotificationEnableInstruction)},
    {LBP3_RESOURCE_CHECK_OFFSET, &ScriptHookInstruction, sizeof(ScriptHookInstruction)},
    {LBP3_FORCEJOIN_PATCH_OFFSET, LBP3ForceJoinPatch, LBP3_FORCEJOIN_PATCH_LENGTH},
    {LBP3_RESOURCE_URL_HIGH_OFFSET, &ResourceURLHigh, sizeof(uint32_t), INDIRECT},
    {LBP3_RESOURCE_URL_LOW_OFFSET, &ResourceURLLow, sizeof(uint32_t), INDIRECT},
    {LBP3_RESOURCE_URL_BRANCH_OFFSET, &ResourceURLBranch, sizeof(uint32_t), INDIRECT},
};

GamePatch LBP3JPPatches[] = {
    {LBP3_JP_NETWORK_KEY_OFFSET, &NetworkKey, LBP_NETWORK_KEY_SIZE, INDIRECT},
    {LBP3_JP_USER_AGENT_OFFSET, &UserAgent, LBP_USER_AGENT_LENGTH, INDIRECT},
    {LBP3_JP_HTTPS_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP3_JP_HTTP_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP3_JP_PRESENCE_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP3_JP_LIVE_URL_OFFSET, &ServerURL, LBP_PS3_PROD_URL_LENGTH, INDIRECT},
    {LBP3_JP_DIGEST_OFFSET, &ServerDigest, LBP_DIGEST_LENGTH, INDIRECT},
    {LBP3_JP_NOTIFICATION_ENABLE_OFFSET, &NotificationEnableInstruction, sizeof(NotificationEnableInstruction)},
    {LBP3_JP_RESOURCE_CHECK_OFFSET, &ScriptHookInstruction, sizeof(ScriptHookInstruction)},
    {LBP3_JP_FORCEJOIN_PATCH_OFFSET, LBP3JPForceJoinPatch, LBP3_JP_FORCEJOIN_PATCH_LENGTH},
    {LBP3_JP_RESOURCE_URL_HIGH_OFFSET, &ResourceURLHigh, sizeof(uint32_t), INDIRECT},
    {LBP3_JP_RESOURCE_URL_LOW_OFFSET, &ResourceURLLow, sizeof(uint32_t), INDIRECT},
    {LBP3_JP_RESOURCE_URL_BRANCH_OFFSET, &ResourceURLBranch, sizeof(uint32_t), INDIRECT},
};

size_t LBP1PatchesCount = sizeof(LBP1Patches) / sizeof(GamePatch);
size_t LBP2PatchesCount = sizeof(LBP2Patches) / sizeof(GamePatch);
size_t LBP3PatchesCount = sizeof(LBP3Patches) / sizeof(GamePatch);
size_t LBP3JPPatchesCount = sizeof(LBP3JPPatches) / sizeof(GamePatch);

void ApplyGamePatches(GamePatch *patches, size_t count)
{
    sys_pid_t thisPid = sys_process_getpid();

    for (size_t i = 0; i < count; i++)
    {
        if (patches[i].offset == 0)
            break;

        if (patches[i].type == INDIRECT)
        {
            void *source = *(void **)patches[i].source;
            if (source)
            {
                LogLn("Applying indirect patch to offset 0x%X", patches[i].offset);
                WriteProcessMemory(thisPid, (void *)patches[i].offset, source, patches[i].size);
            }
        }
        else if (patches[i].source)
        {
            LogLn("Applying direct patch to offset 0x%X", patches[i].offset);
            WriteProcessMemory(thisPid, (void *)patches[i].offset, patches[i].source, patches[i].size);
        }
    }
}

// Makes the game's resource URL function use ResourceURL (see offsets.h): reg is the register it keeps
// the server in, skip_scheme whether the game adds "http://" itself, and branch_offset, unless 0,
// where to jump to format_offset, past the game's own choice of server
void SetResourceURLInstructions(int reg, int skip_scheme, uint32_t branch_offset, uint32_t format_offset)
{
    // The plugin's addresses are below 0x80000000, so lis doesn't sign-extend
    uint32_t address = (uint32_t)ResourceURL + (skip_scheme ? strlen("http://") : 0);

    ResourceURLInstructions[0] = 0x3C000000 | reg << 21 | address >> 16;                // lis reg, address@h
    ResourceURLInstructions[1] = 0x60000000 | reg << 21 | reg << 16 | (address & 0xFFFF); // ori reg, reg, address@l
    ResourceURLHigh = &ResourceURLInstructions[0];
    ResourceURLLow = &ResourceURLInstructions[1];

    if (branch_offset)
    {
        ResourceURLInstructions[2] = RelativeBranch((void *)format_offset, (void *)branch_offset);
        ResourceURLBranch = &ResourceURLInstructions[2];
    }
}

GameBuild GetLBPGameBuild()
{
    if (((char *)LBP1_USER_AGENT_OFFSET)[15] == '$')
        return BUILD_LBP1;
    if (((char *)LBP2_USER_AGENT_OFFSET)[18] == '2')
        return BUILD_LBP2;
    if (((char *)LBP3_USER_AGENT_OFFSET)[18] == '2')
        return BUILD_LBP3;
    if (((char *)LBP3_JP_USER_AGENT_OFFSET)[18] == '2')
        return BUILD_LBP3_JP;
    return BUILD_UNKNOWN;
}
