// The same scetool, built for the Mac/Linux host: a reference to check the PPU's output against.
//   scetool-host <rap dir> decrypt <in> <out>
//   scetool-host <rap dir> encrypt-npdrm <content id> <in> <out>
//   scetool-host <rap dir> encrypt-disc <in> <out>
//   scetool-host <rap dir> info <in>
//   scetool-host - hook <in> <out> <sprx path>     the spike's SPRXPatcher port (src/hook.c)
#include <stdio.h>
#include <string.h>

#include "../src/hook.h"

int libscetool_init(void);
void rap_set_directory(char *dir);
void frontend_decrypt(char *in, char *out);
void frontend_encrypt(char *in, char *out);
void frontend_print_infos(const char *file);
void set_npdrm_encrypt_options(void);
void set_disc_encrypt_options(void);
void set_npdrm_content_id(char *content_id);

int main(int argc, char **argv) {
	if (argc < 4)
		return 2;
	if (!strcmp(argv[2], "hook") && argc == 6) {
		int rc = hook_eboot(argv[3], argv[4], argv[5]);
		if (rc)
			printf("hook failed: %d\n", rc);
		return rc ? 1 : 0;
	}
	libscetool_init();
	rap_set_directory(argv[1]);
	const char *cmd = argv[2];
	if (!strcmp(cmd, "decrypt") && argc == 5)
		frontend_decrypt(argv[3], argv[4]);
	else if (!strcmp(cmd, "info") && argc == 4)
		frontend_print_infos(argv[3]);
	else if (!strcmp(cmd, "encrypt-npdrm") && argc == 6) {
		set_npdrm_encrypt_options();
		set_npdrm_content_id(argv[3]);
		frontend_encrypt(argv[4], argv[5]);
	} else if (!strcmp(cmd, "encrypt-disc") && argc == 5) {
		set_disc_encrypt_options();
		frontend_encrypt(argv[3], argv[4]);
	} else
		return 2;
	return 0;
}
