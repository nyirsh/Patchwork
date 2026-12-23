// FindReleaseTag, ParseReleaseVersion and IsNewerVersion, from src/release.c
#include <string.h>

#include "test.h"
#include "release.h"

static void test_find_tag(void)
{
    char tag[32];

    // The start of a real answer from api.github.com, compact as the API sends it
    const char *json = "{\"url\":\"https://api.github.com/repos/HugeSpaceship/Patchwork/releases/1\","
                       "\"author\":{\"login\":\"someone\",\"id\":1},\"node_id\":\"RE_x\","
                       "\"tag_name\":\"1.3\",\"target_commitish\":\"main\",\"name\":\"1.3\"}";
    CHECK(FindReleaseTag(json, tag, sizeof(tag)));
    CHECK_STR(tag, "1.3");

    // Pretty-printed
    CHECK(FindReleaseTag("{\n  \"tag_name\" : \"v1.0.1\",\n", tag, sizeof(tag)));
    CHECK_STR(tag, "v1.0.1");

    // Cut off before the value ends: not found yet, read more
    CHECK(!FindReleaseTag("{\"tag_name\":\"1.", tag, sizeof(tag)));
    CHECK(!FindReleaseTag("{\"tag_name\":", tag, sizeof(tag)));
    CHECK(!FindReleaseTag("{\"tag_na", tag, sizeof(tag)));
    CHECK(!FindReleaseTag("{\"message\":\"Not Found\"}", tag, sizeof(tag)));
    CHECK(!FindReleaseTag("{\"tag_name\":null}", tag, sizeof(tag)));

    // A long tag is cut to fit
    char small[4];
    CHECK(FindReleaseTag("{\"tag_name\":\"2.0-rc1\"}", small, sizeof(small)));
    CHECK_STR(small, "2.0");
}

static void test_parse_version(void)
{
    int major = -1, minor = -1;

    CHECK(ParseReleaseVersion("1.3", &major, &minor));
    CHECK(major == 1 && minor == 3);
    CHECK(ParseReleaseVersion("v1.0.1", &major, &minor));
    CHECK(major == 1 && minor == 0);
    CHECK(ParseReleaseVersion("2.0-rc1", &major, &minor));
    CHECK(major == 2 && minor == 0);
    CHECK(ParseReleaseVersion("2.10", &major, &minor));
    CHECK(major == 2 && minor == 10);

    major = minor = -1;
    CHECK(!ParseReleaseVersion("latest", &major, &minor));
    CHECK(!ParseReleaseVersion("prerelease-2.0", &major, &minor));
    CHECK(!ParseReleaseVersion("2", &major, &minor));
    CHECK(!ParseReleaseVersion("2.", &major, &minor));
    CHECK(!ParseReleaseVersion("", &major, &minor));
    CHECK(!ParseReleaseVersion("99999999999.0", &major, &minor));
    CHECK(major == -1 && minor == -1);
}

static void test_newer(void)
{
    CHECK(IsNewerVersion(2, 1, 2, 0));
    CHECK(IsNewerVersion(3, 0, 2, 9));
    CHECK(IsNewerVersion(2, 10, 2, 9));
    CHECK(!IsNewerVersion(2, 0, 2, 0));
    // GitHub's latest can be behind a build from main: 1.3 while this is 2.0
    CHECK(!IsNewerVersion(1, 3, 2, 0));
    CHECK(!IsNewerVersion(1, 9, 2, 0));
}

int main(void)
{
    RUN(test_find_tag);
    RUN(test_parse_version);
    RUN(test_newer);
    return test_summary("release");
}
