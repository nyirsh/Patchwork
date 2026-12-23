#ifndef OFFSETS_H
#define OFFSETS_H

// Global
#define LBP_PS3_PROD_URL_LENGTH 70
#define LBP_DIGEST_LENGTH       18
#define LBP_NETWORK_KEY_SIZE    16
#define LBP_USER_AGENT_LENGTH   22 // Use minimum known size

// resource_url: each build has one function that forms a resource's URL, <server>/r/<hash>. Three
// of its instructions are replaced (see SetResourceURLInstructions in hooks/patches.c): HIGH and LOW
// load ResourceURL's address into the register the function keeps the server in, and BRANCH, where
// there is one, jumps past the game's own choice of server to the code that formats the URL.

// LBP1
#define LBP1_NETWORK_KEY_OFFSET            0x0074C418
#define LBP1_USER_AGENT_OFFSET             0x0079FDA0
#define LBP1_USER_AGENT_LENGTH                     68
#define LBP1_HTTPS_URL_OFFSET              0x00767C40
#define LBP1_HTTP_URL_OFFSET               0x00767CF8
#define LBP1_DIGEST_OFFSET                 0x0079FBC0
#define LBP1_PLAYLIST_OFFSET               0x0074C2C0
#define LBP1_RESOURCE_CHECK_OFFSET         0x00081BC8
#define LBP1_FORCEJOIN_PATCH_OFFSET        0x003ab70c
#define LBP1_FORCEJOIN_PATCH_LENGTH                64
// Appends "/r/" and the hash to the full server URL from get_server_url(0) (0x133714):
// li r3, 0 and the call to it become lis r3 / ori r3 with ResourceURL
#define LBP1_RESOURCE_URL_HIGH_OFFSET      0x00080F34
#define LBP1_RESOURCE_URL_LOW_OFFSET       0x00080F3C
#define LBP1_RESOURCE_URL_REGISTER                  3

// LBP2
#define LBP2_NETWORK_KEY_OFFSET            0x00C248CC
#define LBP2_USER_AGENT_OFFSET             0x00C36320
#define LBP2_USER_AGENT_LENGTH                     22
#define LBP2_HTTPS_URL_OFFSET              0x00C51B68
#define LBP2_HTTP_URL_OFFSET               0x00C51C08
#define LBP2_DIGEST_OFFSET                 0x00C361D0
#define LBP2_NOTIFICATION_ENABLE_OFFSET    0x0023B398
#define LBP2_RESOURCE_CHECK_OFFSET         0x00153D74
#define LBP2_FORCEJOIN_PATCH_OFFSET        0x00285fb8
#define LBP2_FORCEJOIN_PATCH_LENGTH               120
// sprintf()s "http://%s/r/%s" with the server's host in r30, or "http://res%c.%s/r/%s" (0x270328)
#define LBP2_RESOURCE_URL_HIGH_OFFSET      0x00270364
#define LBP2_RESOURCE_URL_LOW_OFFSET       0x00270368
#define LBP2_RESOURCE_URL_BRANCH_OFFSET    0x0027036C
#define LBP2_RESOURCE_URL_FORMAT_OFFSET    0x002703A8
#define LBP2_RESOURCE_URL_REGISTER                 30

// LBP3 v1.26
#define LBP3_NETWORK_KEY_OFFSET            0x00D9D21C
#define LBP3_NAME_OFFSET                   0x00EED406
#define LBP3_USER_AGENT_OFFSET             0x00D8BF50
#define LBP3_USER_AGENT_LENGTH                     22
#define LBP3_HTTPS_URL_OFFSET              0x00D9E5D8
#define LBP3_HTTP_URL_OFFSET               0x00D9E4C4
#define LBP3_DIGEST_OFFSET                 0x00D8BD08
#define LBP3_PRESENCE_URL_OFFSET           0x00D9E53C
#define LBP3_LIVE_URL_OFFSET               0x00D9E58C
#define LBP3_NOTIFICATION_ENABLE_OFFSET    0x002C15D0
#define LBP3_RESOURCE_CHECK_OFFSET         0x001CFC6C
#define LBP3_FORCEJOIN_PATCH_OFFSET        0x0030561C
#define LBP3_FORCEJOIN_PATCH_LENGTH               112
// As in LBP2, with the host in r5 (0x2F3954)
#define LBP3_RESOURCE_URL_HIGH_OFFSET      0x002F3968
#define LBP3_RESOURCE_URL_LOW_OFFSET       0x002F3978
#define LBP3_RESOURCE_URL_BRANCH_OFFSET    0x002F3984
#define LBP3_RESOURCE_URL_FORMAT_OFFSET    0x002F3AA0
#define LBP3_RESOURCE_URL_REGISTER                  5

// LBP3 v1.21 (Japanese latest)
#define LBP3_JP_NETWORK_KEY_OFFSET         0x00D8305C
#define LBP3_JP_NAME_OFFSET                0x00ECCE5E
#define LBP3_JP_USER_AGENT_OFFSET          0x00D71DE8
#define LBP3_JP_USER_AGENT_LENGTH                  22
#define LBP3_JP_HTTPS_URL_OFFSET           0x00D84338
#define LBP3_JP_HTTP_URL_OFFSET            0x00D84224
#define LBP3_JP_DIGEST_OFFSET              0x00D71BA0
#define LBP3_JP_PRESENCE_URL_OFFSET        0x00D8429C
#define LBP3_JP_LIVE_URL_OFFSET            0x00D842EC
#define LBP3_JP_NOTIFICATION_ENABLE_OFFSET 0x002BF520
#define LBP3_JP_RESOURCE_CHECK_OFFSET      0x001CFB08
#define LBP3_JP_FORCEJOIN_PATCH_OFFSET     0x00301e34
#define LBP3_JP_FORCEJOIN_PATCH_LENGTH            112
// As in LBP3 (0x2F0494)
#define LBP3_JP_RESOURCE_URL_HIGH_OFFSET   0x002F04A8
#define LBP3_JP_RESOURCE_URL_LOW_OFFSET    0x002F04B8
#define LBP3_JP_RESOURCE_URL_BRANCH_OFFSET 0x002F04C4
#define LBP3_JP_RESOURCE_URL_FORMAT_OFFSET 0x002F05E0
#define LBP3_JP_RESOURCE_URL_REGISTER               5

#endif //OFFSETS_H
