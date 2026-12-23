// TOMLParse, from src/toml/toml.c (shared with Patchwork-Vita), with the key table prx.c uses
#include <stdio.h>
#include <string.h>

#include "test.h"
#include "toml/toml.h"
#include "globals.h"

// CONFIG_BUF_SIZE is the size of prx.c's toml_buf: ReadFile fills at most one byte less, then a 0

typedef struct
{
    char *server_url;
    char *resource_url;
    char *join_key;
    char *digest_key;
    int enable_join_key;
    char *update_server_url;
    int enable_updates;
} Options;

static char buf[CONFIG_BUF_SIZE];
static Options options;
static TOMLError error;

// Parses text the way prx.c does: copied into a zeroed buffer of toml_buf's size, with its key table
static TOMLResult parse(const char *text)
{
    memset(buf, 0, sizeof(buf));
    memset(&options, 0, sizeof(options));
    memset(&error, 0, sizeof(error));
    strncpy(buf, text, sizeof(buf) - 1);

    // Keep in step with the table in src/prx.c
    TOMLKey keys[] = {
        {"patchwork", "server_url", TOML_STRING, &options.server_url},
        {"patchwork", "resource_url", TOML_STRING, &options.resource_url},
        {"patchwork", "join_key", TOML_STRING, &options.join_key},
        {"patchwork", "digest_key", TOML_STRING, &options.digest_key},
        {"patchwork", "enable_join_key", TOML_BOOL, &options.enable_join_key},
        {"updates", "update_server", TOML_STRING, &options.update_server_url},
        {"updates", "enable_updates", TOML_BOOL, &options.enable_updates},
    };
    return TOMLParse(buf, keys, sizeof(keys) / sizeof(keys[0]), &error);
}

static void test_example_config(void)
{
    // The example shipped in the repo
    FILE *file = fopen("../src/patchwork.toml", "rb");
    CHECK(file != NULL);
    if (!file)
        return;
    char text[CONFIG_BUF_SIZE] = {0};
    size_t read = fread(text, 1, sizeof(text) - 1, file);
    fclose(file);
    CHECK(read > 0 && read < sizeof(text) - 1);

    CHECK(parse(text) == TOML_OK);
    CHECK_STR(options.server_url, "http://lbp.lbpbonsai.com/lbp");
    CHECK_STR(options.digest_key, "CustomServerDigest");
    CHECK_STR(options.join_key, "password123");
    CHECK(options.enable_join_key == 1);
    CHECK_STR(options.update_server_url, "http://10.0.0.1:8000/update");
    CHECK(options.enable_updates == 1);
}

static void test_missing_keys_stay_unset(void)
{
    CHECK(parse("[patchwork]\nserver_url = \"http://a/lbp\"\n") == TOML_OK);
    CHECK_STR(options.server_url, "http://a/lbp");
    CHECK(options.join_key == NULL);
    CHECK(options.digest_key == NULL);
    CHECK(options.enable_join_key == 0);
    CHECK(options.update_server_url == NULL);
    CHECK(options.enable_updates == 0);
}

static void test_empty_file(void)
{
    CHECK(parse("") == TOML_OK);
    CHECK(options.server_url == NULL);
}

static void test_crlf_bom_and_comments(void)
{
    CHECK(parse("\xEF\xBB\xBF# Patchwork\r\n"
                "[patchwork]   # main\r\n"
                "server_url='http://a/lbp'   # literal string\r\n"
                "enable_join_key = false\r\n") == TOML_OK);
    CHECK_STR(options.server_url, "http://a/lbp");
    CHECK(options.enable_join_key == 0);
}

static void test_escapes(void)
{
    CHECK(parse("[patchwork]\njoin_key = \"a\\\"b\\\\c\\u0041\"\n") == TOML_OK);
    CHECK_STR(options.join_key, "a\"b\\cA");
}

static void test_other_sections_and_unknown_keys_ignored(void)
{
    CHECK(parse("[patchwork]\n"
                "lobby_name = \"pod\"\n"
                "server_url = \"http://a/lbp\"\n"
                "[other]\n"
                "server_url = \"http://wrong/\"\n"
                "count = 3\n") == TOML_OK);
    CHECK_STR(options.server_url, "http://a/lbp");
}

// resource_url is optional: prx.c leaves resources on server_url without it
static void test_resource_url(void)
{
    CHECK(parse("[patchwork]\nserver_url = \"http://a/lbp\"\nresource_url = \"http://cdn.example.com/lbp/\"\n") == TOML_OK);
    CHECK_STR(options.server_url, "http://a/lbp");
    CHECK_STR(options.resource_url, "http://cdn.example.com/lbp/");

    CHECK(parse("[patchwork]\nserver_url = \"http://a/lbp\"\n") == TOML_OK);
    CHECK(options.resource_url == NULL);
}

// The same key name in [updates] isn't [patchwork]'s, and the other way round
static void test_sections_kept_apart(void)
{
    CHECK(parse("[updates]\nserver_url = \"http://wrong/\"\n[patchwork]\nenable_updates = true\n") == TOML_OK);
    CHECK(options.server_url == NULL);
    CHECK(options.enable_updates == 0);
}

// Errors, with the line they're on
static void test_errors(void)
{
    CHECK(parse("[patchwork]\nserver_url = \"http://a\n") == TOML_ERR_STRING);
    CHECK(error.line == 2);
    CHECK(error.message != NULL);

    CHECK(parse("server_url = \"http://a\"\n") == TOML_ERR_NO_SECTION);
    CHECK(error.line == 1);

    CHECK(parse("[patchwork]\nenable_join_key = \"yes\"\n") == TOML_ERR_TYPE);
    CHECK(parse("[patchwork]\nserver_url = true\n") == TOML_ERR_TYPE);

    CHECK(parse("[patchwork]\njoin_key = \"a\"\n\njoin_key = \"b\"\n") == TOML_ERR_DUPLICATE);
    CHECK(error.line == 4);

    CHECK(parse("[patchwork]\nserver_url = [\"a\"]\n") == TOML_ERR_UNSUPPORTED);
    CHECK(parse("[patchwork]\nserver_url = \"\"\"a\"\"\"\n") == TOML_ERR_UNSUPPORTED);
    CHECK(parse("[patchwork]\nserver_url \"a\"\n") == TOML_ERR_SYNTAX);
}

// The largest file ReadFile hands over: CONFIG_BUF_SIZE - 1 bytes
static void test_full_buffer(void)
{
    char text[CONFIG_BUF_SIZE];
    const char *head = "[patchwork]\nserver_url = \"http://a/lbp\"\n# ";
    size_t len = strlen(head);
    memcpy(text, head, len);
    memset(text + len, 'x', sizeof(text) - 1 - len);
    text[sizeof(text) - 1] = '\0';

    CHECK(parse(text) == TOML_OK);
    CHECK_STR(options.server_url, "http://a/lbp");
}

// Every key at the longest prx.c accepts (URLs 69 characters, the digest 18), plus a long join key
// fits with room to spare: the old 312-byte buffer turned configs like this one away
static void test_longest_config(void)
{
    char url[70];
    memcpy(url, "http://", 7);
    memset(url + 7, 'u', sizeof(url) - 8);
    url[sizeof(url) - 1] = '\0';

    char text[2 * CONFIG_BUF_SIZE];
    int len = snprintf(text, sizeof(text),
                       "# Patchwork configuration\n"
                       "[patchwork]\n"
                       "server_url = \"%s\"\n"
                       "resource_url = \"%s\"\n"
                       "digest_key = \"dddddddddddddddddd\"\n"
                       "join_key = \"jjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjjj\"\n"
                       "enable_join_key = true\n"
                       "\n"
                       "[updates]\n"
                       "update_server = \"%s\"\n"
                       "enable_updates = false\n",
                       url, url, url);
    CHECK(len > 312);
    // Leaves room for comments as long as the rest
    CHECK(2 * len < CONFIG_MAX_SIZE);

    CHECK(parse(text) == TOML_OK);
    CHECK_STR(options.server_url, url);
    CHECK_STR(options.resource_url, url);
    CHECK_STR(options.update_server_url, url);
    CHECK(options.enable_join_key == 1);
}

// Nothing is written past the text's 0: prx.c's toml_buf is on the stack
static void test_no_writes_past_text(void)
{
    const char *text = "[patchwork]\njoin_key = \"a\\tb\"\nserver_url = \"x\n";
    memset(buf, 0x5A, sizeof(buf));
    size_t len = strlen(text);
    memcpy(buf, text, len + 1);
    memset(&options, 0, sizeof(options));

    TOMLKey keys[] = {
        {"patchwork", "server_url", TOML_STRING, &options.server_url},
        {"patchwork", "join_key", TOML_STRING, &options.join_key},
    };
    CHECK(TOMLParse(buf, keys, 2, &error) == TOML_ERR_STRING);
    int untouched = 1;
    for (size_t i = len + 1; i < sizeof(buf); i++)
        untouched &= buf[i] == 0x5A;
    CHECK(untouched);
}

int main(void)
{
    RUN(test_example_config);
    RUN(test_missing_keys_stay_unset);
    RUN(test_empty_file);
    RUN(test_crlf_bom_and_comments);
    RUN(test_escapes);
    RUN(test_other_sections_and_unknown_keys_ignored);
    RUN(test_resource_url);
    RUN(test_sections_kept_apart);
    RUN(test_errors);
    RUN(test_full_buffer);
    RUN(test_longest_config);
    RUN(test_no_writes_past_text);
    return test_summary("toml");
}
