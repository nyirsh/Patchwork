// What host/preview.c sets for host/system_host.c
#ifndef PATCHWORK_APP_HOST_H
#define PATCHWORK_APP_HOST_H

// The folder standing in for the PS3's root (dev_hdd0, dev_bdvd under it)
extern char host_root[512];
// What the keyboard returns: NULL for cancelled; starting with + for what was there, then the rest
extern const char *host_typed;
// What every HTTP request gets, NULL for no answer
extern const char *host_http_reply;
extern int host_circle_confirms;

void host_make_folders(const char *real);

#endif
