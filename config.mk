# PS3DK (https://github.com/FirebirdTA01/PS3DK): its toolchain is in $(PS3DEV), its SDK in $(PS3DK).
# The nyirsh/vitals-ps3-sdk image has it in /opt/ps3dk-src/stage/ps3dev
PS3DEV ?= /usr/local/ps3dev
PS3DK ?= $(PS3DEV)/ps3dk
# gcc -mprx reads PS3DK to find the SDK's libraries, and runs prx-gen from PS3DEV's bin
export PS3DK
export PATH := $(PS3DEV)/bin:$(PATH)

PPU_PREFIX = $(PS3DEV)/ppu/bin/powerpc64-ps3-elf-

CC = $(PPU_PREFIX)gcc
LD = $(PPU_PREFIX)gcc
AS = $(PPU_PREFIX)as

# PSL1GHT's make_sprx, which signs with a game's auth ID (PS3DK's can't): scripts/install-make-sprx.sh
MAKE_SPRX ?= psl1ght-make_sprx
# PS3DK's: adds the TOC restores after the plugin's calls into the firmware
SPRXLINKER ?= sprxlinker

PATCHWORK_VERSION_MAJOR = 2
PATCHWORK_VERSION_MINOR = 0

CFLAGS = -std=c99 -Wall -I./src
CFLAGS += -DPATCHWORK_VERSION_MAJOR=$(PATCHWORK_VERSION_MAJOR) -DPATCHWORK_VERSION_MINOR=$(PATCHWORK_VERSION_MINOR)

# Put your PS3's local IP here to use the install/run targets on the Makefile
PS3_IP ?= 10.0.0.2
