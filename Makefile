include ./config.mk

.DEFAULT_GOAL := all

# Only the targets that build need PS3DK
ifeq ($(wildcard $(CC)),)
ifneq ($(filter-out print-version clean patch-tool,$(or $(MAKECMDGOALS),all)),)
$(error PS3DK's compiler isn't in $(PS3DEV): set PS3DEV to where PS3DK is, or build in the nyirsh/vitals-ps3-sdk image)
endif
endif

SRC_DIR  = src
OBJS_DIR = objs

SRC_DIRS = \
	$(SRC_DIR) \
	$(SRC_DIR)/tools \
	$(SRC_DIR)/hooks \
	$(SRC_DIR)/toml \

PRX_TARGET = patchwork.prx

PPU_LIBS = -lsha256 -lhttp_util_stub -lhttp_stub -lssl_stub -lnet_stub

# GNU ld has no --strip-unused-data: -mprx already drops unused sections with --gc-sections
PPU_PRX_LDFLAGS = -zgenprx -lio_stub -lfs_stub -lsysutil_stub -lsysmodule_stub \
	-Wl,-Map,$(OBJS_DIR)/$(basename $(PRX_TARGET)).map

# The signed module, for consoles and RPCS3. There's no fake-signed one any more: fake-signed
# modules shut a HEN console down as they load
SPRX_TARGET = $(basename $(PRX_TARGET))-signed.sprx
SYM_TARGET  = $(basename $(PRX_TARGET)).sym

C_SRCS := $(foreach d,$(SRC_DIRS),$(wildcard $(d)/*.c))
ASM_SRCS := $(foreach d,$(SRC_DIRS),$(wildcard $(d)/*.s))

C_OBJS   := $(C_SRCS:%.c=$(OBJS_DIR)/%.ppu.o)
ASM_OBJS := $(ASM_SRCS:%.s=$(OBJS_DIR)/%.ppu.o)

OBJS := $(C_OBJS) $(ASM_OBJS)
DEPS := $(OBJS:.ppu.o=.ppu.d)
-include $(DEPS)

$(OBJS_DIR)/%.ppu.o: %.c
	@mkdir -p $(dir $@)
	$(CC) -c $(CFLAGS) -Wp,-MMD,$(@:.ppu.o=.ppu.d),-MT,$@ -o $@ $<

$(OBJS_DIR)/%.ppu.o: %.s
	@mkdir -p $(dir $@)
	$(AS) -mregnames -o $@ $<

print-version:
	$(info ${PATCHWORK_VERSION_MAJOR}.${PATCHWORK_VERSION_MINOR})

all: $(SPRX_TARGET)

# -mprx links the module and has prx-gen turn it into a PRX
$(SYM_TARGET): $(OBJS)
	@mkdir -p $(dir $@)
	$(LD) -mprx $(OBJS) $(PPU_PRX_LDFLAGS) $(PPU_LIBS) -o $@
	prx-gen check $@

# sprxlinker turns the nop after each call into the firmware into the TOC restore (lwz r2,40(r1)),
# which -mprx leaves out: without it the plugin reads the wrong memory after its first such call.
# Then it looks for .sys_proc_prx_param, which only applications have, and exits 1 for a module:
# that one error is expected, any other stops the build (patchwork.prx is only made once it passed)
$(PRX_TARGET): $(SYM_TARGET)
	cp $(SYM_TARGET) $@.tmp
	@out=$$($(SPRXLINKER) $@.tmp 2>&1); status=$$?; \
	if [ $$status -ne 0 ] && ! printf '%s' "$$out" | grep -q 'no .sys_proc_prx_param section'; then \
		printf '%s\n' "$$out" >&2; exit $$status; \
	fi
	mv $@.tmp $@

# Patchwork is loaded into the game's process, so it's signed like a game's module (the game auth ID)
$(SPRX_TARGET): $(PRX_TARGET)
	$(MAKE_SPRX) $(PRX_TARGET) $(SPRX_TARGET) --game

# The PS3 app (app/), carrying the plugin: app/build/patchwork-app.pkg. With PS3DK's CMake toolchain
# file, from its source tree: the nyirsh/vitals-ps3-sdk image's by default
PS3DK_TOOLCHAIN ?= /opt/ps3dk-src/cmake/ps3-ppu-toolchain.cmake

app: $(SPRX_TARGET)
	@# The package's rule doesn't see the plugin change: without the old package, it's built again
	rm -f app/build/patchwork-app.pkg app/build/patchwork-app.gnpdrm.pkg
	PS3DEV=$(PS3DEV) cmake -Wno-deprecated -S app -B app/build -DCMAKE_TOOLCHAIN_FILE=$(PS3DK_TOOLCHAIN)
	PS3DEV=$(PS3DEV) cmake --build app/build

clean:
	rm -rf $(OBJS_DIR) $(PRX_TARGET) $(PRX_TARGET).tmp $(SYM_TARGET) $(SPRX_TARGET) patchgen patchwork-rpcs3-patch.yml app/build

patch-tool:
	go build -o patchgen ./tools/patch_generator/cmd/patch_generator

patches: $(PRX_TARGET) patch-tool
	./patchgen -input ./$(PRX_TARGET) -config ./lbpdefs -output ./patchwork-rpcs3-patch.yml

.PHONY: all app clean print-version patch-tool patches install run

ifeq ($(OS),WINDOWS_NT)
install: $(SPRX_TARGET)
	pwsh .\scripts\install.ps1 -PS3IP $(PS3_IP)
else
install: $(SPRX_TARGET)
	curl -T ./$(SPRX_TARGET) ftp://$(PS3_IP)/dev_hdd0/plugins/patchwork.sprx
endif

ifeq ($(OS),WINDOWS_NT)
run: install
	pwsh .\scripts\run.ps1 -PS3IP $(PS3_IP)
else
run: install
	curl http://$(PS3_IP)/play.ps3
endif
