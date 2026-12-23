#ifndef GLOBALS_H
#define GLOBALS_H

#define STR1(x) #x
#define STR(x) STR1(x)

#define BUILD_VERSION = __DATE__ ""

#define MAIN_CONFIG_PATH "/dev_hdd0/plugins/patchwork/patchwork.toml"
#define CONFIG_SECTION_MAIN "patchwork"
#define CONFIG_SECTION_UPDATES "updates"
// The largest config file Patchwork reads, in bytes: room for every key at its longest, with
// comments to spare. Its buffer, on start()'s stack, has one more byte for the closing 0.
#define CONFIG_MAX_SIZE 1023
#define CONFIG_BUF_SIZE (CONFIG_MAX_SIZE + 1)

#define SIZE_64K (64 * 1024)

#define SUCCESS_MESSAGE_WITH_PW "/popup.ps3?Patchwork%20" STR(PATCHWORK_VERSION_MAJOR) "." STR(PATCHWORK_VERSION_MINOR) "%20Loaded%20for%20LBPX%0ALobby%20password%20has%20been%20set&icon=8&snd=5"
#define SUCCESS_MESSAGE_RANDOM_PW "/popup.ps3?Patchwork%20" STR(PATCHWORK_VERSION_MAJOR) "." STR(PATCHWORK_VERSION_MINOR) "%20Loaded%20for%20LBPX%0ALobby%20password%20has%20been%20randomized&icon=8&snd=5"
#define SUCCESS_MESSAGE_WITHOUT_PW "/popup.ps3?Patchwork%20" STR(PATCHWORK_VERSION_MAJOR) "." STR(PATCHWORK_VERSION_MINOR) "%20Loaded%20for%20LBPX%0ALobby%20password%20is%20disabled&icon=8&snd=5"

// A build of a game Patchwork has addresses for. One game can have several builds (LBP3 has the
// 1.26 one and the Japanese 1.21 one), each with its own patches.
typedef enum GameBuild
{
    BUILD_UNKNOWN = 0,
    BUILD_LBP1,    // 01.30
    BUILD_LBP2,    // 01.33
    BUILD_LBP3,    // 01.26
    BUILD_LBP3_JP, // 01.21
} GameBuild;

// Which LittleBigPlanet a build is: 1, 2 or 3; 0 for BUILD_UNKNOWN
static inline int GameSeries(GameBuild build)
{
    switch (build)
    {
    case BUILD_LBP1:
        return 1;
    case BUILD_LBP2:
        return 2;
    case BUILD_LBP3:
    case BUILD_LBP3_JP:
        return 3;
    default:
        return 0;
    }
}

#endif // GLOBALS_H