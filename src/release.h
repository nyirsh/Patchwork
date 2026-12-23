#ifndef RELEASE_H
#define RELEASE_H

#include <stddef.h>

// Reading the version out of GitHub's answer about the latest release. No SDK calls, so the host
// tests can run it.

// Copies the "tag_name" value from a GitHub release's JSON into tag, cut to size - 1 characters.
// The JSON may be cut off anywhere: returns 0 when the whole value isn't there.
int FindReleaseTag(const char *json, char *tag, size_t size);

// Reads major and minor from a release tag: "1.3", "v1.0.1" (patch numbers are ignored) or
// "2.0-rc1". Returns 0 when the tag doesn't start with a version.
int ParseReleaseVersion(const char *tag, int *major, int *minor);

// Whether major.minor is newer than current_major.current_minor
int IsNewerVersion(int major, int minor, int current_major, int current_minor);

#endif // RELEASE_H
