#!/bin/sh
# Builds the spike in the nyirsh/vitals-ps3-sdk image. Run from Patchwork's root:
#   docker run --rm -v "$PWD":/src -v <libscetool-go>/scetool:/scetool:ro -w /src nyirsh/vitals-ps3-sdk \
#     sh experiments/eboot-spike/build.sh
# Needs zlib 1.3.1's sources in dumps/eboot-spike/zlib-1.3.1 (fetch-zlib.sh). Everything it writes is
# under dumps/eboot-spike/, which is gitignored: the scetool copy has the keys in its files.h.
set -eu
OUT=/src/dumps/eboot-spike
export PS3DEV=/opt/ps3dk-src/stage/ps3dev
export PS3DK=$PS3DEV/ps3dk
export PATH=$PS3DEV/bin:$PS3DEV/ppu/bin:$PATH

# scetool for a big-endian host: its byte swaps are keyed on LITTLE_ENDIAN, which newlib also defines (as
# 1234), so they are keyed on SCETOOL_LITTLE_ENDIAN instead, set only on little-endian hosts
rm -rf "$OUT/scetool"
mkdir -p "$OUT"
cp -R /scetool "$OUT/scetool"
sed -i \
  -e 's/^#if defined(__x86_64__) || defined(__aarch64__)$/#if defined(__x86_64__) || defined(__aarch64__)\n#define SCETOOL_LITTLE_ENDIAN 1\n#elif defined(__powerpc64__) || defined(__PPU__)/' \
  -e 's/^#ifdef LITTLE_ENDIAN$/#ifdef SCETOOL_LITTLE_ENDIAN/' \
  -e '/^#ifndef LITTLE_ENDIAN$/,/^#endif \/\/ ifndef$/d' \
  -e 's/^\ttypedef char s8;$/#if defined(__PPU__)\n#ifdef __cplusplus\n}\n#endif\n#include <ppu-types.h>\n#ifdef __cplusplus\nextern "C" {\n#endif\n#else\n\ttypedef char s8;/' \
  -e 's/^\ttypedef unsigned int u32;$/\ttypedef unsigned int u32;\n#endif/' \
  -e 's/^#if defined(_WIN32) \&\& defined(_MSC_VER)$/#if defined(__PPU__)\n#elif defined(_WIN32) \&\& defined(_MSC_VER)/' \
  "$OUT/scetool/types.h"

# scetool bug, on every host: _sce_encrypt_header encrypts the metadata info with the keyset's own riv as
# the CBC IV, which CBC overwrites. The next SELF of that key revision in the same process then decrypts
# to garbage (and crashes reading its optional headers). Encrypt with a copy, as the decrypt does.
grep -q 'AES_ENCRYPT, sizeof(metadata_info_t), ks->riv, ptr, ptr' "$OUT/scetool/sce.cpp"
sed -i 's/AES_ENCRYPT, sizeof(metadata_info_t), ks->riv, ptr, ptr);/AES_ENCRYPT, sizeof(metadata_info_t), (memcpy(iv, ks->riv, 0x10), iv), ptr, ptr);/' \
  "$OUT/scetool/sce.cpp"

cmake -Wno-deprecated -S /src/experiments/eboot-spike -B "$OUT/build" \
  -DCMAKE_TOOLCHAIN_FILE=/opt/ps3dk-src/cmake/ps3-ppu-toolchain.cmake \
  -DSCETOOL_DIR="$OUT/scetool" -DZLIB_DIR="$OUT/zlib-1.3.1"
cmake --build "$OUT/build" -j4
