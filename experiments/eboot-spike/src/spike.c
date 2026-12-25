// EBOOT spike: can the PS3 decrypt, hook and re-encrypt a game's EBOOT.BIN itself?
//
// A bare PPU program, no UI. It reads a job list and runs it with scetool, ported to the PPU:
//   /dev_hdd0/eboot-spike/jobs.txt, one job per line ('#' starts a comment):
//     rap <dir>                          where the .rap licences are (default: RPCS3's exdata)
//     rif <dir> <act.dat>                .rif + act.dat licences instead (needs the console's IDPS)
//     idps                               read the console's IDPS (syscall 870), for .rif
//     decrypt <in> <out>
//     encrypt-npdrm <content id> <in> <out>
//     encrypt-disc <in> <out>
//     hook <in> <out> <sprx path>        the SPRXPatcher hook (hook.c)
//     copy <in> <out>                    e.g. the EBOOT.BIN.ORIG backup
// and prints each step and its time to the TTY and to /dev_hdd0/eboot-spike/spike.log (a retail console
// shows no TTY), ending with "SPIKE DONE" or "SPIKE FAILED". RPCS3 empties /dev_hdd0/tmp at boot, so the
// jobs are not there. scetool's own messages only reach the TTY.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sys_time.h>
#include <sys/lv2_syscall.h>

#include "hook.h"

// scetool's C entry points (its sources are C++, built with extern "C")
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

#define JOBS "/dev_hdd0/eboot-spike/jobs.txt"
#define LOG "/dev_hdd0/eboot-spike/spike.log"

static FILE *log_file;

// To the TTY and the log
static void say(const char *fmt, ...) {
	va_list ap;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	if (log_file) {
		va_start(ap, fmt);
		vfprintf(log_file, fmt, ap);
		va_end(ap);
		fflush(log_file);
	}
}

static long file_size(const char *path) {
	struct stat st;
	return stat(path, &st) == 0 ? (long)st.st_size : -1;
}

static int copy_file(const char *in, const char *out) {
	FILE *f = fopen(in, "rb"), *g;
	if (!f)
		return -1;
	g = fopen(out, "wb");
	if (!g) {
		fclose(f);
		return -1;
	}
	static char buf[1 << 16];
	size_t n;
	int rc = 0;
	while ((n = fread(buf, 1, sizeof buf, f)) > 0)
		if (fwrite(buf, 1, n, g) != n) {
			rc = -1;
			break;
		}
	fclose(f);
	if (fclose(g) != 0)
		rc = -1;
	return rc;
}

// The console's IDPS: lv2 syscall 870 (sys_ss_get_console_id) writes 16 bytes. HEN and CFW allow it.
static int get_idps(unsigned char idps[16]) {
	static unsigned char buf[16] __attribute__((aligned(16)));
	lv2syscall1(870, (u64)(u32)buf);
	int rc = (int)p1;
	if (rc == 0)
		memcpy(idps, buf, 16);
	return rc;
}

static int run(char *line) {
	char *argv[6] = {0};
	int argc = 0;
	for (char *t = strtok(line, " \t\r\n"); t && argc < 6; t = strtok(NULL, " \t\r\n"))
		argv[argc++] = t;
	if (argc == 0 || argv[0][0] == '#')
		return 0;

	const char *cmd = argv[0];
	char *out = NULL;
	if (!strcmp(cmd, "rap") && argc == 2) {
		rap_set_directory(argv[1]);
	} else if (!strcmp(cmd, "rif") && argc == 3) {
		set_rif_file_path(argv[1]);
		set_act_dat_file_path(argv[2]);
	} else if (!strcmp(cmd, "idps") && argc == 1) {
		unsigned char idps[16];
		int rc = get_idps(idps);
		if (rc != 0) {
			say("SPIKE idps: syscall 870 returned %#x\n", rc);
			return -1;
		}
		// Only its first bytes: the rest identifies the console
		say("SPIKE idps: %02x%02x%02x%02x...\n", idps[0], idps[1], idps[2], idps[3]);
		set_idps_key(idps);
	} else if (!strcmp(cmd, "decrypt") && argc == 3) {
		remove(argv[2]);
		frontend_decrypt(argv[1], argv[2]);
		out = argv[2];
	} else if (!strcmp(cmd, "encrypt-npdrm") && argc == 4) {
		remove(argv[3]);
		set_npdrm_encrypt_options();
		set_npdrm_content_id(argv[1]);
		frontend_encrypt(argv[2], argv[3]);
		out = argv[3];
	} else if (!strcmp(cmd, "encrypt-disc") && argc == 3) {
		remove(argv[2]);
		set_disc_encrypt_options();
		frontend_encrypt(argv[1], argv[2]);
		out = argv[2];
	} else if (!strcmp(cmd, "hook") && argc == 4) {
		remove(argv[2]);
		int rc = hook_eboot(argv[1], argv[2], argv[3]);
		if (rc != 0) {
			say("SPIKE hook: failed (%d)\n", rc);
			return -1;
		}
		out = argv[2];
	} else if (!strcmp(cmd, "copy") && argc == 3) {
		if (copy_file(argv[1], argv[2]) != 0) {
			say("SPIKE copy: failed\n");
			return -1;
		}
		out = argv[2];
	} else {
		say("SPIKE unknown job: %s (%d words)\n", cmd, argc);
		return -1;
	}
	if (out) {
		long size = file_size(out);
		say("SPIKE %s -> %s: %ld bytes\n", cmd, out, size);
		if (size <= 0)
			return -1;
	}
	return 0;
}

int main(void) {
	log_file = fopen(LOG, "w");
	say("SPIKE start\n");
	if (libscetool_init() != 0) {
		say("SPIKE FAILED: scetool init\n");
		return 1;
	}
	rap_set_directory("/dev_hdd0/home/00000001/exdata");

	FILE *f = fopen(JOBS, "r");
	if (!f) {
		say("SPIKE FAILED: no " JOBS "\n");
		return 1;
	}
	static char line[1024];
	int failed = 0;
	while (!failed && fgets(line, sizeof line, f)) {
		char shown[1024];
		snprintf(shown, sizeof shown, "%s", line);
		shown[strcspn(shown, "\r\n")] = 0;
		if (shown[0] && shown[0] != '#')
			say("SPIKE job: %s\n", shown);
		system_time_t t0 = sys_time_get_system_time();
		failed = run(line) != 0;
		long ms = (long)((sys_time_get_system_time() - t0) / 1000);
		if (shown[0] && shown[0] != '#')
			say("SPIKE took %ld ms\n", ms);
	}
	fclose(f);
	say(failed ? "SPIKE FAILED\n" : "SPIKE DONE\n");
	if (log_file)
		fclose(log_file);
	return failed;
}
