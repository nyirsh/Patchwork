#ifndef UPDATE_H
#define UPDATE_H

// Asks GitHub, over HTTPS, for Patchwork's latest release
#define RELEASES_API_URL "https://api.github.com/repos/HugeSpaceship/Patchwork/releases/latest"

// How long each step of the check may take before it gives up; the game waits for it to start
#define UPDATE_CHECK_TIMEOUT_USEC (5 * 1000 * 1000)

// Asks GitHub for the latest release. Returns 1 and fills major and minor when it's newer than this
// build, 0 when this build is up to date, and -1 when the check failed (the log says why).
int CheckForNewRelease(int *major, int *minor);

#endif // UPDATE_H
