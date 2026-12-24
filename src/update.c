#include <stdint.h>
#include <string.h>

#include <sys/memory.h>
#include <netex/net.h>
#include <cell/http.h>
#include <cell/ssl.h>

// PS3DK's sys_net_initialize_network_ex() and sys_net_finalize_network() wrap the firmware's in code
// that needs newlib and pthreads, which a module can't use: call the firmware's own, as the Sony SDK did
extern int __ps3dk_raw_sys_net_initialize_network_ex(sys_net_initialize_parameter_t *param);
extern int __ps3dk_raw_sys_net_finalize_network(void);
#define sys_net_initialize_network_ex __ps3dk_raw_sys_net_initialize_network_ex
#define sys_net_finalize_network __ps3dk_raw_sys_net_finalize_network

#include "update.h"
#include "release.h"
#include "globals.h"
#include "tools/util.h"

// The pools libssl and libhttp work in. sys_memory_allocate hands out 64 KB pages.
#define SSL_POOL_SIZE (256 * 1024)
#define HTTP_POOL_SIZE (128 * 1024)

// tag_name comes early in GitHub's answer, after the release's URLs and its author: stop reading
// once it's in, or once this much has come without it
#define RELEASE_JSON_LIMIT 4096

static size_t RoundUpTo64K(size_t size)
{
    return (size + SIZE_64K - 1) & ~(size_t)(SIZE_64K - 1);
}

static void *Allocate(size_t size)
{
    sys_addr_t address = 0;
    if (sys_memory_allocate(RoundUpTo64K(size), SYS_MEMORY_PAGE_SIZE_64K, &address) != CELL_OK)
        return NULL;
    return (void *)address;
}

static void Free(void *pointer)
{
    if (pointer)
        sys_memory_free((sys_addr_t)pointer);
}

// Sends the request and copies the tag out of GitHub's answer. Returns 1 when it was found.
static int FetchLatestTag(CellHttpClientId client, char *tag, size_t tag_size)
{
    char uri_pool[256];
    CellHttpUri uri;
    int err = cellHttpUtilParseUri(&uri, RELEASES_API_URL, uri_pool, sizeof(uri_pool), NULL);
    if (err < 0)
    {
        LogLn("Update check: failed to parse the URL: 0x%08X", err);
        return 0;
    }

    CellHttpTransId trans;
    err = cellHttpCreateTransaction(&trans, client, CELL_HTTP_METHOD_GET, &uri);
    if (err < 0)
    {
        LogLn("Update check: failed to create the request: 0x%08X", err);
        return 0;
    }

    int found = 0;
    int32_t status = 0;
    size_t length = 0;
    static char json[RELEASE_JSON_LIMIT + 1];
    CellHttpHeader accept = {"Accept", "application/vnd.github+json"};
    cellHttpRequestAddHeader(trans, &accept);

    // The TLS handshake happens here, so a firmware that can't talk to GitHub fails here
    err = cellHttpSendRequest(trans, NULL, 0, NULL);
    if (err < 0)
    {
        LogLn("Update check: request to GitHub failed: 0x%08X", err);
        goto done;
    }

    err = cellHttpResponseGetStatusCode(trans, &status);
    if (err < 0 || status != 200)
    {
        LogLn("Update check: GitHub answered %d (0x%08X)", (int)status, err);
        goto done;
    }

    while (length < RELEASE_JSON_LIMIT)
    {
        size_t received = 0;
        err = cellHttpRecvResponse(trans, json + length, RELEASE_JSON_LIMIT - length, &received);
        if (err < 0)
        {
            LogLn("Update check: failed to read GitHub's answer: 0x%08X", err);
            goto done;
        }
        if (received == 0)
            break;
        length += received;
        json[length] = '\0';

        if (FindReleaseTag(json, tag, tag_size))
        {
            found = 1;
            break;
        }
    }

    if (!found)
        LogLn("Update check: no tag_name in the first %d bytes of GitHub's answer", (int)length);

done:
    cellHttpDestroyTransaction(trans);
    return found;
}

int CheckForNewRelease(int *major, int *minor)
{
    int result = -1;
    void *ssl_pool = NULL;
    void *http_pool = NULL;
    char *certs = NULL;
    int net_up = 0, ssl_up = 0, http_up = 0, https_up = 0, client_up = 0;
    CellHttpClientId client;
    CellHttpsData ca_list;
    size_t certs_size = 0;
    char tag[32];
    int latest_major, latest_minor;

    int err = sys_net_initialize_network();
    if (err < 0)
    {
        LogLn("Update check: failed to start networking: 0x%08X", err);
        goto end;
    }
    net_up = 1;

    ssl_pool = Allocate(SSL_POOL_SIZE);
    http_pool = Allocate(HTTP_POOL_SIZE);
    if (!ssl_pool || !http_pool)
    {
        LogLn("Update check: out of memory");
        goto end;
    }

    // Something else using libssl or libhttp already would lose them when this ends them: leave
    // it alone and skip the check
    err = cellSslInit(ssl_pool, SSL_POOL_SIZE);
    if (err < 0)
    {
        LogLn("Update check: failed to start libssl: 0x%08X", err);
        goto end;
    }
    ssl_up = 1;

    // The firmware's own list of trusted certificate authorities
    err = cellSslCertificateLoader(CELL_SSL_LOAD_CERT_ALL, NULL, 0, &certs_size);
    if (err < 0 || certs_size == 0)
    {
        LogLn("Update check: failed to size the certificate list: 0x%08X", err);
        goto end;
    }
    certs = Allocate(certs_size);
    if (!certs)
    {
        LogLn("Update check: out of memory for %d bytes of certificates", (int)certs_size);
        goto end;
    }
    err = cellSslCertificateLoader(CELL_SSL_LOAD_CERT_ALL, certs, certs_size, NULL);
    if (err < 0)
    {
        LogLn("Update check: failed to load the certificate list: 0x%08X", err);
        goto end;
    }

    err = cellHttpInit(http_pool, HTTP_POOL_SIZE);
    if (err < 0)
    {
        LogLn("Update check: failed to start libhttp: 0x%08X", err);
        goto end;
    }
    http_up = 1;

    ca_list.ptr = certs;
    ca_list.size = certs_size;
    err = cellHttpsInit(1, &ca_list);
    if (err < 0)
    {
        LogLn("Update check: failed to start HTTPS: 0x%08X", err);
        goto end;
    }
    https_up = 1;

    err = cellHttpCreateClient(&client);
    if (err < 0)
    {
        LogLn("Update check: failed to create an HTTP client: 0x%08X", err);
        goto end;
    }
    client_up = 1;

    // GitHub's API turns away requests without a User-Agent
    cellHttpClientSetUserAgent(client, "Patchwork/" MAJOR_STR "." MINOR_STR);
    cellHttpClientSetConnTimeout(client, UPDATE_CHECK_TIMEOUT_USEC);
    cellHttpClientSetSendTimeout(client, UPDATE_CHECK_TIMEOUT_USEC);
    cellHttpClientSetRecvTimeout(client, UPDATE_CHECK_TIMEOUT_USEC);

    if (!FetchLatestTag(client, tag, sizeof(tag)))
        goto end;

    if (!ParseReleaseVersion(tag, &latest_major, &latest_minor))
    {
        LogLn("Update check: can't read a version from the tag \"%s\"", tag);
        goto end;
    }

    LogLn("Update check: latest release is %s", tag);
    if (IsNewerVersion(latest_major, latest_minor, PATCHWORK_VERSION_MAJOR, PATCHWORK_VERSION_MINOR))
    {
        *major = latest_major;
        *minor = latest_minor;
        result = 1;
    }
    else
    {
        result = 0;
    }

end:
    if (client_up)
        cellHttpDestroyClient(client);
    if (https_up)
        cellHttpsEnd();
    if (http_up)
        cellHttpEnd();
    if (ssl_up)
        cellSslEnd();
    Free(certs);
    Free(http_pool);
    Free(ssl_pool);
    if (net_up)
        sys_net_finalize_network();
    return result;
}
