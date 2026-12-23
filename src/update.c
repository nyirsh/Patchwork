#include "update.h"

// hash as a lowercase hex string, like the one the server sends: hex holds 64 characters and a 0
static void HashToHex(const unsigned char *hash, char *hex) {
    const char *digits = "0123456789abcdef";
    for (int i = 0; i < CELL_SHA256_DIGEST_SIZE; i++) {
        hex[i * 2] = digits[hash[i] >> 4];
        hex[i * 2 + 1] = digits[hash[i] & 0xF];
    }
    hex[CELL_SHA256_DIGEST_SIZE * 2] = '\0';
}

// Whether the server's hex hash is ours, in either case
static int SameHash(const char *server, const char *ours) {
    size_t i = 0;
    for (; ours[i]; i++) {
        if (tolower((unsigned char)server[i]) != ours[i])
            return 0; // Also stops at the end of a shorter server hash
    }
    return server[i] == '\0';
}

// Header code is ugly, can be cleaned up if we had a heap allocator
// return 0 if we are up to date, 1 if we downloaded a new update, and 2 for an error
// TODO: We need some kind of logging that can send stuff to stdout and a log file
int DownloadUpdate(void *pool, size_t pool_size, char *server_url) {
    int err = 0;

    LogLn("\nstart download update\n");
    if (!pool || pool_size <= 0) {
        LogLn("ERROR: invalid pool size");
        return 2; // Invalid pool, immediately fail
    }

    HttpContext ctx = HttpContext_ctor(pool, pool_size);

    HttpTransaction trans = HttpTransaction_ctor(&ctx, server_url, CELL_HTTP_METHOD_GET);

    CellHttpHeader version_header = {
        HEADER_CLIENT_VERSION, 
        MAJOR_STR "." MINOR_STR
    };

    cellHttpRequestAddHeader(trans.trans_id, &version_header);
    
    HttpTransactionSendRequest(&trans);
    if (trans.err < 0) {
        HttpTransaction_dtor(&trans);
        HttpContext_dtor(&ctx);
        LogLn("ERROR: failed to make request");
        return 2; // Request wasnt sent, immediately fail

    }

    CellHttpHeader hash_header;
    size_t required = 0;
    
    // Initial pass to get buffer size, this is dumb but sony said so
    trans.err = cellHttpResponseGetHeader(trans.trans_id, NULL, HEADER_SPRX_HASH, NULL, NULL, &required);
    if (trans.err < 0) {
        LogLn("ERROR: transaction error");
        err = 2;
    }

    char header_pool[required];
    trans.err = cellHttpResponseGetHeader(
        trans.trans_id, 
        &hash_header, 
        HEADER_SPRX_HASH,
        header_pool, 
        required, 
        &required
    );

    if (trans.err < 0) {
        err = 2;
        LogLn("ERROR: transaction error 2");
    }

    if (trans.status_code == 204) {
        err = 0;
    }

    if (trans.status_code == 200) {
        unsigned char hash_buf[CELL_SHA256_DIGEST_SIZE];
        HttpDownloadFile(&ctx, &trans, DOWNLOAD_PATH, hash_buf);

        char downloaded_hash[CELL_SHA256_DIGEST_SIZE * 2 + 1];
        HashToHex(hash_buf, downloaded_hash);
        LogLn("Server's hash:     %s", hash_header.value);
        LogLn("Downloaded's hash: %s", downloaded_hash);

        if (SameHash(hash_header.value, downloaded_hash)) {
            err = 1;
        } else {
            err = 2;
            LogLn("ERROR: hash mismatch");
        }
    }

    HttpTransaction_dtor(&trans);
    HttpContext_dtor(&ctx);

    return err;
}

int InstallUpdate(char *path) {
    return CopyFile(DOWNLOAD_PATH, path);
}

// Perhaps leave network and mempool initialization to caller
int TryUpdateAndInstall(char *url) {
    if (sys_net_initialize_network() == 0) {
        return 2;
    }

    sys_addr_t http_pool = NULL;
    sys_memory_allocate(SIZE_64K, SYS_MEMORY_PAGE_SIZE_64K, &http_pool);
    int err = DownloadUpdate((void *)http_pool, SIZE_64K, url);
    sys_memory_free(http_pool);
    sys_net_finalize_network();

    if (err == 1) {
        InstallUpdate("/dev_hdd0/plugins/patchwork.sprx");
    }
    if (err == 2) {
        LogLn("Update failed");
        ERROR_DIALOG("Failed to update patchwork");
    }
    if (err == 1) {
        LogLn("No patchwork update available");
    }

    return err;
}

int TryRestartModule() {
    LogLn("Restarting module");

    int result = 0;
    sys_prx_id_t my_id = sys_prx_get_my_module_id();
    sys_prx_id_t new_prx_id = sys_prx_load_module(INSTALL_PATH, 0, NULL);

    PatchworkLaunchArgs args = { my_id, 1 };

    int ret = sys_prx_start_module(new_prx_id, 1, &args, &result, 0, NULL);
    if (ret < CELL_OK) {
        ERROR_DIALOG("Failed to restart patchwork");
    }

    return ret;
}
