// The app's files, from app/src/model.c: a game's config for the plugin, the saved servers, PARAM.SFO,
// the releases Patchwork patches and AutoDiscover
#include <stdlib.h>
#include <string.h>

#include "../../tests/test.h"
#include "../src/model.h"
#include "toml/toml.h"

static void test_titles(void)
{
    CHECK(PW_TITLE_COUNT == 41);
    const PwTitle *lbp2 = pw_title_find("BCES00850");
    CHECK(lbp2 && lbp2->series == 2);
    CHECK(pw_build_supported(lbp2, "01.33"));
    CHECK(!pw_build_supported(lbp2, "01.32"));
    CHECK_STR(pw_supported_version(pw_title_find("BCUS98148")), "01.30");
    CHECK_STR(pw_supported_version(pw_title_find("NPEA00515")), "01.26");
    // Japan's LittleBigPlanet 3 stopped at 01.21
    CHECK_STR(pw_supported_version(pw_title_find("BCJS30095")), "01.21");
    CHECK_STR(pw_supported_version(pw_title_find("NPJA00123")), "01.21");
    CHECK(!pw_build_supported(pw_title_find("BCJS30095"), "01.26"));
    CHECK(pw_title_find("PCSF00021") == NULL);
    CHECK(!pw_build_supported(NULL, "01.30"));
    CHECK_STR(pw_series_name(3), "LittleBigPlanet 3");
    // No release listed twice
    for (unsigned i = 0; i < PW_TITLE_COUNT; i++)
        for (unsigned j = i + 1; j < PW_TITLE_COUNT; j++)
            CHECK(strcmp(PW_TITLES[i].title_id, PW_TITLES[j].title_id) != 0);
}

static void test_config_parse(void)
{
    PwConfig config;
    char error[128];
    // The plugin's sample, src/patchwork.toml
    CHECK(pw_config_parse("# This is an example of the main configuration\n[patchwork]\n"
                          "server_url = \"http://lbp.lbpbonsai.com/lbp\"\ndigest_key = \"CustomServerDigest\"\n"
                          "join_key = \"password123\"\nenable_join_key = true\n\n[updates]\nenable_updates = true\n",
                          &config, error, sizeof(error)) == PW_CONFIG_OK);
    CHECK_STR(config.server_url, "http://lbp.lbpbonsai.com/lbp");
    CHECK_STR(config.digest_key, "CustomServerDigest");
    CHECK_STR(config.join_key, "password123");
    CHECK_STR(config.resource_url, "");
    CHECK(config.enable_join_key && config.enable_updates);
    CHECK_STR(error, "");

    // The plugin's defaults: a missing enable_join_key is off, a missing enable_updates on; keys it
    // doesn't know (the old updater's update_server) are ignored
    CHECK(pw_config_parse("[patchwork]\njoin_key = 'a\\b'\n[updates]\nupdate_server = \"x\"\n", &config, error,
                          sizeof(error)) == PW_CONFIG_OK);
    CHECK_STR(config.join_key, "a\\b");
    CHECK(!config.enable_join_key && config.enable_updates);

    // What the plugin would read none of: its defaults, and why
    CHECK(pw_config_parse("[patchwork]\nserver_url = \"http://a\"\nenable_join_key = yes\n", &config, error,
                          sizeof(error)) == PW_CONFIG_INVALID);
    CHECK_STR(config.server_url, "");
    CHECK(strncmp(error, "Line 3", 6) == 0);
    CHECK(pw_config_parse("server_url = \"http://a\"\n", &config, error, sizeof(error)) == PW_CONFIG_INVALID);

    char big[1100];
    memset(big, '#', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0';
    CHECK(pw_config_parse(big, &config, error, sizeof(error)) == PW_CONFIG_TOO_BIG);
    big[PW_CONFIG_MAX_SIZE] = '\0';
    CHECK(pw_config_parse(big, &config, error, sizeof(error)) == PW_CONFIG_OK);
}

static void test_config_format(void)
{
    PwConfig config;
    pw_config_default(&config);
    CHECK(config.enable_join_key && config.enable_updates && !config.join_key[0]);
    char text[2048];
    CHECK(pw_config_format(&config, text, sizeof(text)) > 0);
    CHECK_STR(text, "# Written by the Patchwork app\n[patchwork]\njoin_key = \"\"\nenable_join_key = true\n\n"
                    "[updates]\nenable_updates = true\n");

    PwServer server = {"Other", "http://other/lbp", "http://cdn/lbp", "Key"};
    pw_config_use_server(&config, &server);
    pw_copy(config.join_key, sizeof(config.join_key), "se\"cr\\et\n");
    config.enable_updates = 0;
    CHECK(pw_config_format(&config, text, sizeof(text)) > 0);
    CHECK_STR(text, "# Written by the Patchwork app\n[patchwork]\nserver_url = \"http://other/lbp\"\n"
                    "resource_url = \"http://cdn/lbp\"\ndigest_key = \"Key\"\njoin_key = \"se\\\"cr\\\\et\"\n"
                    "enable_join_key = true\n\n[updates]\nenable_updates = false\n");

    // What the app writes, the plugin reads back the same
    PwConfig again;
    char error[128];
    CHECK(pw_config_parse(text, &again, error, sizeof(error)) == PW_CONFIG_OK);
    CHECK_STR(again.server_url, "http://other/lbp");
    CHECK_STR(again.resource_url, "http://cdn/lbp");
    CHECK_STR(again.digest_key, "Key");
    CHECK_STR(again.join_key, "se\"cr\\et");
    CHECK(again.enable_join_key && !again.enable_updates);

    // No server: the join key stays for when one is chosen again
    pw_config_use_server(&config, NULL);
    CHECK(pw_config_format(&config, text, sizeof(text)) > 0);
    CHECK(strstr(text, "server_url") == NULL && strstr(text, "digest_key") == NULL);
    CHECK(strstr(text, "join_key = \"se") != NULL);

    // Never more than the plugin reads, nor more than out holds
    memset(config.join_key, 'k', sizeof(config.join_key) - 1);
    config.join_key[sizeof(config.join_key) - 1] = '\0';
    memset(config.server_url, 'u', sizeof(config.server_url) - 1);
    config.server_url[sizeof(config.server_url) - 1] = '\0';
    memcpy(config.resource_url, config.server_url, sizeof(config.resource_url));
    memcpy(config.digest_key, config.join_key, sizeof(config.digest_key));
    int length = pw_config_format(&config, text, sizeof(text));
    CHECK(length > 0 && length <= PW_CONFIG_MAX_SIZE);
    CHECK(pw_config_format(&config, text, 40) == -1);
}

static void test_problems(void)
{
    PwServer server = {"S", "http://lbp.example.com/lbp", "", "CustomServerDigest"};
    CHECK(pw_server_problem(&server) == NULL);
    // 69 characters fit, 70 don't (LBP_PS3_PROD_URL_LENGTH)
    char url[80] = "http://";
    memset(url + 7, 'a', 62);
    url[69] = '\0';
    pw_copy(server.url, sizeof(server.url), url);
    CHECK(pw_server_problem(&server) == NULL);
    // Spaces at its end are trimmed by the plugin
    strcat(url, "  ");
    pw_copy(server.url, sizeof(server.url), url);
    CHECK(pw_server_problem(&server) == NULL);
    url[69] = 'a';
    url[70] = '\0';
    pw_copy(server.url, sizeof(server.url), url);
    CHECK(pw_server_problem(&server) != NULL);
    pw_copy(server.url, sizeof(server.url), "http://a/lbp");

    // The digest key: 18 characters at most
    pw_copy(server.digest_key, sizeof(server.digest_key), "CustomServerDigest!");
    CHECK(pw_server_problem(&server) != NULL);
    pw_copy(server.digest_key, sizeof(server.digest_key), "");

    // The resource URL: http:// only, a / at its end not counted
    pw_copy(server.resource_url, sizeof(server.resource_url), "https://cdn.example/r");
    CHECK(pw_server_problem(&server) != NULL);
    pw_copy(server.resource_url, sizeof(server.resource_url), "http://cdn.example/");
    CHECK(pw_server_problem(&server) == NULL);
    url[69] = '/';
    pw_copy(server.resource_url, sizeof(server.resource_url), url);
    CHECK(pw_server_problem(&server) == NULL);

    PwConfig config;
    pw_config_default(&config);
    pw_config_use_server(&config, &server);
    CHECK(pw_config_problem(&config) == NULL);
    pw_copy(config.server_url, sizeof(config.server_url), url);
    strcat(config.server_url, "xx");
    CHECK(pw_config_problem(&config) != NULL);
}

static void test_servers(void)
{
    PwServerList list;
    CHECK(pw_servers_parse("# saved\n[[server]]\nname = \"Mine\"\nurl = \"https://a.example/lbp\"\n"
                           "digest_key = \"Custom\\\"Digest\"\n\n[[server]]\nurl = 'http://b.example:10061/lbp'\n"
                           "[[server]]\nname = \"no url\"\n",
                           &list) == 2);
    CHECK_STR(list.items[0].name, "Mine");
    CHECK_STR(list.items[0].digest_key, "Custom\"Digest");
    CHECK_STR(list.items[1].name, "b.example");
    CHECK(pw_servers_find(&list, "https://a.example/lbp/") == 0);
    CHECK(pw_servers_find(&list, "https://c.example/lbp") == -1);

    char text[2048];
    CHECK(pw_servers_format(&list, text, sizeof(text)) > 0);
    PwServerList again;
    CHECK(pw_servers_parse(text, &again) == 2);
    CHECK(memcmp(&list.items[0], &again.items[0], sizeof(PwServer)) == 0);
    CHECK(memcmp(&list.items[1], &again.items[1], sizeof(PwServer)) == 0);
    CHECK(pw_servers_format(&list, text, 40) == -1);
}

static void test_sfo(void)
{
    // A PARAM.SFO with APP_VER = "01.33" and TITLE_ID = "BCES00850"
    unsigned char sfo[128] = {0, 'P', 'S', 'F', 1, 1, 0, 0};
    const unsigned keys = 20 + 2 * 16, values = keys + 20;
    sfo[8] = keys, sfo[12] = values, sfo[16] = 2;
    unsigned char *e = sfo + 20;
    e[0] = 0, e[2] = 0x04, e[3] = 0x02, e[4] = 6, e[8] = 8, e[12] = 0;
    e += 16;
    e[0] = 8, e[2] = 0x04, e[3] = 0x02, e[4] = 10, e[8] = 12, e[12] = 8;
    memcpy(sfo + keys, "APP_VER\0TITLE_ID\0", 17);
    memcpy(sfo + values, "01.33\0\0\0BCES00850\0", 18);
    char out[16];
    CHECK(pw_sfo_string(sfo, sizeof(sfo), "APP_VER", out, sizeof(out)) == 0);
    CHECK_STR(out, "01.33");
    CHECK(pw_sfo_string(sfo, sizeof(sfo), "TITLE_ID", out, sizeof(out)) == 0);
    CHECK_STR(out, "BCES00850");
    CHECK(pw_sfo_string(sfo, sizeof(sfo), "CATEGORY", out, sizeof(out)) == -1);
    CHECK(pw_sfo_string(sfo, 10, "APP_VER", out, sizeof(out)) == -1);
}

static void test_autodiscover(void)
{
    char urls[2][PW_URL_SIZE];
    CHECK(pw_autodiscover_urls("lbp.example.com", urls) == 1);
    CHECK(strcmp(urls[0], "https://lbp.example.com/autodiscover") == 0);
    CHECK(pw_autodiscover_urls("  http://lbp.example.com:10061/lbp/ ", urls) == 2);
    CHECK(strcmp(urls[0], "http://lbp.example.com:10061/lbp/autodiscover") == 0);
    CHECK(strcmp(urls[1], "http://lbp.example.com:10061/autodiscover") == 0);
    CHECK(pw_autodiscover_urls("https://lbp.example.com/autodiscover", urls) == 1);
    CHECK(strcmp(urls[0], "https://lbp.example.com/autodiscover") == 0);
    CHECK(pw_autodiscover_urls("", urls) == 0);

    PwAutodiscover found;
    // Refresh's reply
    const char *refresh = "{\"version\":3,\"serverBrand\":\"Pigna \\\"LBP\\\" (Refresh)\",\"serverDescription\":\"x\","
                          "\"url\":\"https:\\/\\/lbp.example.com\\/lbp\",\"bannerImageUrl\":null,\"usesCustomDigestKey\":true}";
    CHECK(pw_autodiscover_parse(refresh, "https://lbp.example.com/autodiscover", &found) == 0);
    CHECK(strcmp(found.brand, "Pigna \"LBP\" (Refresh)") == 0);
    CHECK(strcmp(found.url, "https://lbp.example.com/lbp") == 0);
    CHECK(found.custom_digest == 1);
    // A server that left its external URL at its own machine
    const char *local = "{ \"serverBrand\" : \"Refresh (Refresh)\", \"url\" : \"http://127.0.0.1:10061/lbp/\","
                        " \"usesCustomDigestKey\" : false }";
    CHECK(pw_autodiscover_parse(local, "https://lbp.pigna.casa/autodiscover", &found) == 0);
    CHECK(strcmp(found.url, "https://lbp.pigna.casa/lbp") == 0);
    CHECK(found.custom_digest == 0);
    CHECK(found.moved == 1);
    CHECK(strcmp(found.digest_key, "") == 0 && !found.digest_given);
    CHECK(pw_autodiscover_parse(refresh, "https://lbp.example.com/autodiscover", &found) == 0);
    CHECK(strcmp(found.digest_key, "CustomServerDigest") == 0 && !found.digest_given);
    // AutoDiscover 4: the keys themselves
    const char *v4 = "{\"version\":4,\"serverBrand\":\"B\",\"url\":\"https://b.example/lbp\",\"usesCustomDigestKey\":false,"
                     "\"digestKeys\":{\"sha1\":\"Our{Own}\\\"Key\",\"hmac\":\"Ps4Key\"},\"serverOwner\":\"me\"}";
    CHECK(pw_autodiscover_parse(v4, "https://b.example/autodiscover", &found) == 0);
    CHECK(strcmp(found.digest_key, "Our{Own}\"Key") == 0 && found.digest_given);
    // Only a PS4 key: the flag decides
    const char *hmac_only = "{\"url\":\"https://c.example/lbp\",\"usesCustomDigestKey\":true,\"digestKeys\":{\"hmac\":\"K\"}}";
    CHECK(pw_autodiscover_parse(hmac_only, "https://c.example/autodiscover", &found) == 0);
    CHECK(strcmp(found.digest_key, "CustomServerDigest") == 0 && !found.digest_given);
    CHECK(pw_autodiscover_parse("<html>503</html>", "https://x/autodiscover", &found) == -1);
    CHECK(pw_autodiscover_parse("{\"serverBrand\":\"No URL\"}", "https://x/autodiscover", &found) == -1);
}

static void put_be(unsigned char *p, unsigned long long value, int bytes)
{
    for (int i = bytes - 1; i >= 0; i--, value >>= 8)
        p[i] = (unsigned char)value;
}

// A SELF's start as an update's EBOOT has it: control infos of type 1 and 3 (NPDRM) at 0x100
static void test_self_npd(void)
{
    static unsigned char self[0x400];
    memset(self, 0, sizeof(self));
    memcpy(self, "SCE\0", 4);
    put_be(self + 0x58, 0x100, 8);
    put_be(self + 0x60, 0x30 + 0x90, 8);
    put_be(self + 0x100, 1, 4);
    put_be(self + 0x104, 0x30, 4);
    put_be(self + 0x130, 3, 4);
    put_be(self + 0x134, 0x90, 4);
    memcpy(self + 0x140, "NPD\0", 4);
    put_be(self + 0x148, PW_NPD_LICENSE_FREE, 4);
    strcpy((char *)self + 0x150, "UP9000-BCUS98148_00-GLBPPATCH0000001");
    PwNpd npd;
    CHECK(pw_self_npd(self, sizeof(self), &npd) == 1);
    CHECK_STR(npd.content_id, "UP9000-BCUS98148_00-GLBPPATCH0000001");
    CHECK(npd.license == PW_NPD_LICENSE_FREE);
    // Cut before its NPDRM header: none found, and nothing read past the end
    CHECK(pw_self_npd(self, 0x150, &npd) == 0);
    // A disc's EBOOT: no type 3
    put_be(self + 0x130, 2, 4);
    CHECK(pw_self_npd(self, sizeof(self), &npd) == 0);
    // A size of 0 stops the walk
    put_be(self + 0x130, 3, 4);
    put_be(self + 0x104, 0, 4);
    CHECK(pw_self_npd(self, sizeof(self), &npd) == 0);
    // A decrypted ELF isn't a SELF
    memcpy(self, "\x7f" "ELF", 4);
    CHECK(pw_self_npd(self, sizeof(self), &npd) == -1);
    CHECK(pw_self_npd(self, 16, &npd) == -1);
}

static void test_fnv(void)
{
    // FNV-1a 32's published values
    CHECK(pw_fnv1a(PW_FNV_START, "", 0) == 0x811c9dc5u);
    CHECK(pw_fnv1a(PW_FNV_START, "a", 1) == 0xe40c292cu);
    CHECK(pw_fnv1a(PW_FNV_START, "foobar", 6) == 0xbf9cf968u);
    // Carried on in pieces: the same
    CHECK(pw_fnv1a(pw_fnv1a(PW_FNV_START, "foo", 3), "bar", 3) == 0xbf9cf968u);
}

int main(void)
{
    RUN(test_titles);
    RUN(test_config_parse);
    RUN(test_config_format);
    RUN(test_problems);
    RUN(test_servers);
    RUN(test_sfo);
    RUN(test_autodiscover);
    RUN(test_self_npd);
    RUN(test_fnv);
    return test_summary("app model");
}
