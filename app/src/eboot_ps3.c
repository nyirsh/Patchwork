// sys_eboot_* on the PS3: a game's EBOOT patched to load the plugin, on the console itself, with
// scetool (libscetool-go's, built for the PPU: see CMakeLists.txt) and hook.c (SPRXPatcher's hook).
// Refresher does the same on a computer; what a real PS3 needs on top of it (found on a 4.93 CFW):
//   - an EBOOT in /dev_hdd0/game is encrypted again as NPDRM with its own content ID: a disc-type one
//     there is skipped for the disc's own EBOOT, without an error
//   - the IDPS (for a digital game's .rif licence) can't come from lv2 (syscall 870 answers EPERM to a
//     game's process): webMAN MOD's /idps.ps3 writes it to /dev_hdd0/idps.hex
#include "system.h"

#include <cell/cell_fs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/lv2_syscall.h>

#include "hook.h"

// scetool's C entry points (C++, exported with extern "C")
int libscetool_init(void);
void rap_set_directory(char *dir);
void set_rif_file_path(const char *dir);
void set_act_dat_file_path(const char *path);
void set_idps_key(const unsigned char *idps);
void frontend_decrypt(char *in, char *out);
void frontend_encrypt(char *in, char *out);
void set_npdrm_encrypt_options(void);
void set_disc_encrypt_options(void);
void set_npdrm_content_id(char *content_id);

// The decrypted ELFs, in the app's own folder while it works, deleted after
#define WORK_DIR PW_APP_DIR "/work"
#define WORK_ELF WORK_DIR "/eboot.elf"
#define WORK_HOOKED WORK_DIR "/hooked.elf"
#define WORK_CHECK WORK_DIR "/check.elf"
// Licences: .rap files (CFW's place for them), or an account's .rif with its act.dat
#define RAP_DIR "/dev_hdd0/exdata"
#define HOME_DIR "/dev_hdd0/home"
#define IDPS_FILE "/dev_hdd0/idps.hex"

static void usrdir_path(const PwTitle *title, const char *name, char *out, size_t size)
{
    snprintf(out, size, "/dev_hdd0/game/%s/USRDIR/%s", title->title_id, name);
}

static long file_size(const char *path)
{
    CellFsStat status;
    return cellFsStat(path, &status) == CELL_FS_SUCCEEDED ? (long)status.st_size : -1;
}

// The file's size and FNV-1a, as "<size> <hash>": -1 when it can't be read
static int file_mark(const char *path, char *out, size_t size)
{
    int fd;
    if (cellFsOpen(path, CELL_FS_O_RDONLY, &fd, NULL, 0) != CELL_FS_SUCCEEDED)
        return -1;
    static unsigned char buffer[64 * 1024];
    unsigned long hash = PW_FNV_START;
    unsigned long long total = 0;
    uint64_t n = 0;
    int rc = 0;
    while ((rc = cellFsRead(fd, buffer, sizeof(buffer), &n)) == CELL_FS_SUCCEEDED && n > 0)
    {
        hash = pw_fnv1a(hash, buffer, (size_t)n);
        total += n;
    }
    cellFsClose(fd);
    if (rc != CELL_FS_SUCCEEDED)
        return -1;
    snprintf(out, size, "%llu %08lx", total, hash);
    return 0;
}

SysEboot sys_eboot_state(const PwTitle *title)
{
    char eboot[128], orig[128], marker[128];
    usrdir_path(title, "EBOOT.BIN", eboot, sizeof(eboot));
    usrdir_path(title, "EBOOT.BIN.ORIG", orig, sizeof(orig));
    usrdir_path(title, "EBOOT.BIN.PATCHWORK", marker, sizeof(marker));
    if (file_size(eboot) <= 0)
        return SYS_EBOOT_NONE;
    if (file_size(orig) <= 0)
        return SYS_EBOOT_ORIGINAL;
    // The EBOOT the app wrote, as it wrote it: anything else is an update's (or Refresher's, which
    // keeps no such mark: it counts as the game's own, and patching it again stops at the hook)
    char *saved = sys_read(marker, NULL);
    char now[64];
    int same = saved && file_mark(eboot, now, sizeof(now)) == 0 && strncmp(saved, now, strlen(now)) == 0;
    free(saved);
    return same ? SYS_EBOOT_PATCHED : SYS_EBOOT_REPLACED;
}

// The console's IDPS, for a .rif: lv2's (HEN), else webMAN MOD's file, asked for when it's not there
// (and deleted after, as the app made it). 0, or -1
static int get_idps(unsigned char idps[16])
{
    static unsigned char from_lv2[16] __attribute__((aligned(16)));
    lv2syscall1(870, (uint64_t)(uintptr_t)from_lv2);
    if ((int)p1 == 0)
    {
        memcpy(idps, from_lv2, 16);
        return 0;
    }
    int asked = 0;
    if (!sys_exists(IDPS_FILE))
    {
        char reply[256], error[160];
        sys_http_get("http://127.0.0.1/idps.ps3", reply, sizeof(reply), error, sizeof(error));
        asked = 1;
    }
    size_t size = 0;
    char *data = sys_read(IDPS_FILE, &size);
    if (asked)
        cellFsUnlink(IDPS_FILE);
    int rc = -1;
    if (data && size == 16)
    {
        memcpy(idps, data, 16);
        rc = 0;
    }
    else if (data && size >= 32)
    {
        rc = 0;
        for (int i = 0; i < 16 && rc == 0; i++)
        {
            unsigned value;
            char hex[3] = {data[2 * i], data[2 * i + 1], 0};
            if (sscanf(hex, "%2x", &value) == 1)
                idps[i] = (unsigned char)value;
            else
                rc = -1;
        }
    }
    free(data);
    return rc;
}

// The licence scetool needs to decrypt content_id: a .rap (in /dev_hdd0/exdata, or an account's
// exdata, where RPCS3 keeps them), or the .rif of an account on this PS3 with its act.dat and the
// console's IDPS. 0, or -1 with why not
static int find_licence(const char *content_id, char *error, size_t error_size)
{
    char path[400];
    snprintf(path, sizeof(path), RAP_DIR "/%s.rap", content_id);
    if (sys_exists(path))
    {
        rap_set_directory(RAP_DIR);
        return 0;
    }
    int dir;
    if (cellFsOpendir(HOME_DIR, &dir) == CELL_FS_SUCCEEDED)
    {
        CellFsDirent entry;
        uint64_t n = 0;
        int found = 0;
        static char exdata[300];
        while (!found && cellFsReaddir(dir, &entry, &n) == CELL_FS_SUCCEEDED && n > 0)
        {
            if (entry.d_name[0] == '.')
                continue;
            snprintf(exdata, sizeof(exdata), HOME_DIR "/%s/exdata", entry.d_name);
            snprintf(path, sizeof(path), "%s/%s.rap", exdata, content_id);
            if (sys_exists(path))
            {
                cellFsClosedir(dir);
                rap_set_directory(exdata);
                return 0;
            }
            snprintf(path, sizeof(path), "%s/%s.rif", exdata, content_id);
            if (!sys_exists(path))
                continue;
            snprintf(path, sizeof(path), "%s/act.dat", exdata);
            found = sys_exists(path);
        }
        cellFsClosedir(dir);
        if (found)
        {
            unsigned char idps[16];
            if (get_idps(idps) < 0)
            {
                snprintf(error, error_size,
                         "The game's licence needs this PS3's IDPS, and it couldn't be read: webMAN MOD gives it "
                         "(its /idps.ps3), and isn't running.");
                return -1;
            }
            set_rif_file_path(exdata);
            set_act_dat_file_path(path);
            set_idps_key(idps);
            return 0;
        }
    }
    snprintf(error, error_size,
             "No licence for %s on this PS3: its .rif (in the account that bought it, signed in at least once) "
             "or a .rap in /dev_hdd0/exdata or an account's exdata.",
             content_id);
    return -1;
}

static void remove_work(void)
{
    cellFsUnlink(WORK_ELF);
    cellFsUnlink(WORK_HOOKED);
    cellFsUnlink(WORK_CHECK);
}

int sys_eboot_patch(const SysGame *game, void (*progress)(const char *step), char *error, size_t error_size)
{
    static int scetool_ready;
    char eboot[128], orig[128], marker[128], fresh[128];
    usrdir_path(game->title, "EBOOT.BIN", eboot, sizeof(eboot));
    usrdir_path(game->title, "EBOOT.BIN.ORIG", orig, sizeof(orig));
    usrdir_path(game->title, "EBOOT.BIN.PATCHWORK", marker, sizeof(marker));
    usrdir_path(game->title, "EBOOT.BIN.new", fresh, sizeof(fresh));
    SysEboot state = sys_eboot_state(game->title);
    if (state == SYS_EBOOT_NONE)
    {
        snprintf(error, error_size, "The game has no EBOOT on the hard disk: install its update first.");
        return -1;
    }
    if (state == SYS_EBOOT_PATCHED)
    {
        snprintf(error, error_size, "It's patched already.");
        return -1;
    }

    progress("Reading the EBOOT...");
    size_t size = 0;
    char *head = sys_read(eboot, &size);
    PwNpd npd;
    int npdrm = head ? pw_self_npd((const unsigned char *)head, size < 4096 ? size : 4096, &npd) : -1;
    free(head);
    if (npdrm < 0)
    {
        snprintf(error, error_size, "%s isn't an encrypted EBOOT (SELF).", eboot);
        return -1;
    }
    if (!scetool_ready)
    {
        if (libscetool_init() != 0)
        {
            snprintf(error, error_size, "scetool didn't start.");
            return -1;
        }
        scetool_ready = 1;
    }
    if (npdrm && npd.license != PW_NPD_LICENSE_FREE && find_licence(npd.content_id, error, error_size) < 0)
        return -1;

    cellFsMkdir(WORK_DIR, 0777);
    remove_work();
    cellFsUnlink(fresh);
    int rc = -1;

    progress("Decrypting the EBOOT...");
    frontend_decrypt(eboot, WORK_ELF);
    if (file_size(WORK_ELF) <= 0)
    {
        snprintf(error, error_size, "The EBOOT couldn't be decrypted%s.", npdrm ? ": no key for its licence" : "");
        goto end;
    }

    progress("Adding Patchwork...");
    int hooked = hook_eboot(WORK_ELF, WORK_HOOKED, PW_PLUGIN_PATH);
    if (hooked == -4)
    {
        snprintf(error, error_size, "This EBOOT loads a plugin already (patched by Refresher?).");
        goto end;
    }
    if (hooked != 0)
    {
        snprintf(error, error_size, "The EBOOT couldn't be patched (step %d).", -hooked);
        goto end;
    }
    cellFsUnlink(WORK_ELF);

    progress("Encrypting the EBOOT...");
    if (npdrm)
    {
        set_npdrm_encrypt_options();
        set_npdrm_content_id(npd.content_id);
    }
    else
        set_disc_encrypt_options();
    frontend_encrypt(WORK_HOOKED, fresh);
    if (file_size(fresh) <= 0)
    {
        snprintf(error, error_size, "The patched EBOOT couldn't be encrypted.");
        goto end;
    }

    progress("Checking it...");
    frontend_decrypt(fresh, WORK_CHECK);
    if (file_size(WORK_CHECK) <= 0)
    {
        snprintf(error, error_size, "The patched EBOOT didn't decrypt again: left as it was.");
        goto end;
    }

    progress("Installing it...");
    char mark[64];
    if (file_mark(fresh, mark, sizeof(mark)) < 0)
    {
        snprintf(error, error_size, "The patched EBOOT couldn't be read back.");
        goto end;
    }
    // The game's own kept (replacing a backup from before an update), then the patched one in place
    cellFsUnlink(orig);
    if (cellFsRename(eboot, orig) != CELL_FS_SUCCEEDED)
    {
        snprintf(error, error_size, "The game's EBOOT couldn't be kept as EBOOT.BIN.ORIG.");
        goto end;
    }
    if (cellFsRename(fresh, eboot) != CELL_FS_SUCCEEDED)
    {
        cellFsRename(orig, eboot);
        snprintf(error, error_size, "The patched EBOOT couldn't be put in place.");
        goto end;
    }
    strcat(mark, "\n");
    sys_write(marker, mark, strlen(mark));
    rc = 0;

end:
    remove_work();
    cellFsUnlink(fresh);
    return rc;
}

int sys_eboot_restore(const SysGame *game, char *error, size_t error_size)
{
    char eboot[128], orig[128], marker[128];
    usrdir_path(game->title, "EBOOT.BIN", eboot, sizeof(eboot));
    usrdir_path(game->title, "EBOOT.BIN.ORIG", orig, sizeof(orig));
    usrdir_path(game->title, "EBOOT.BIN.PATCHWORK", marker, sizeof(marker));
    SysEboot state = sys_eboot_state(game->title);
    if (state == SYS_EBOOT_PATCHED)
    {
        cellFsUnlink(eboot);
        if (cellFsRename(orig, eboot) != CELL_FS_SUCCEEDED)
        {
            snprintf(error, error_size, "EBOOT.BIN.ORIG couldn't be put back: it's still there, copy it over "
                                        "EBOOT.BIN with an FTP client.");
            return -1;
        }
    }
    else
    {
        // REPLACED included: the EBOOT there isn't the app's (an update's, or Refresher's), and the backup
        // may be the only copy of the game's own, so neither is touched
        snprintf(error, error_size, "It isn't patched by this app: its EBOOT is left as it is.");
        return -1;
    }
    cellFsUnlink(marker);
    return 0;
}
