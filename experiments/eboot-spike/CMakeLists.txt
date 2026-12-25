# EBOOT spike: scetool and zlib built for the PPU, run by a bare test program (src/spike.c).
# Built by build.sh, out of the source tree: scetool's sources carry the PS3's keys, so they're copied
# under the gitignored dumps/ and never into this folder.
cmake_minimum_required(VERSION 3.20)
project(eboot-spike C CXX)

include(ps3-self)

if(NOT SCETOOL_DIR OR NOT ZLIB_DIR)
  message(FATAL_ERROR "Set SCETOOL_DIR (scetool, patched for the PPU) and ZLIB_DIR (zlib's sources): build.sh does")
endif()

set(ZLIB_SOURCES adler32.c compress.c crc32.c deflate.c infback.c inffast.c inflate.c inftrees.c trees.c
  uncompr.c zutil.c)
list(TRANSFORM ZLIB_SOURCES PREPEND "${ZLIB_DIR}/")
add_library(z STATIC ${ZLIB_SOURCES})
target_include_directories(z PUBLIC "${ZLIB_DIR}")
target_compile_options(z PRIVATE -O2)

# scetool's own headers include its copy of zlib.h: ZLIB_DIR's comes first
set(SCETOOL_SOURCES aes.c sha1.c aes_omac.cpp bn.cpp ec.cpp ecdsa.cpp frontend.cpp keys.cpp list.cpp main.cpp
  mt19937.cpp np.cpp rvk.cpp sce.cpp self.cpp spp.cpp tables.cpp util.cpp)
list(TRANSFORM SCETOOL_SOURCES PREPEND "${SCETOOL_DIR}/")
add_library(scetool STATIC ${SCETOOL_SOURCES})
target_include_directories(scetool BEFORE PRIVATE "${ZLIB_DIR}")
target_include_directories(scetool PRIVATE "${SCETOOL_DIR}")
target_compile_options(scetool PRIVATE -O2 -w -fpermissive -fno-exceptions -fno-asynchronous-unwind-tables)
target_link_libraries(scetool PUBLIC z)

add_executable(eboot-spike src/spike.c src/hook.c)
target_compile_options(eboot-spike PRIVATE -O2 -Wall -Wextra)
target_link_libraries(eboot-spike PRIVATE scetool fs_stub sysutil_stub lv2 m)
set_target_properties(eboot-spike PROPERTIES LINKER_LANGUAGE CXX)

ps3_add_self(eboot-spike)
# A package for the console (HEN or CFW): it installs as an XMB game, EBSP00001
ps3_add_pkg(eboot-spike
  TITLE "EBOOT spike"
  APPID "EBSP00001"
  CONTENTID "UP0001-EBSP00001_00-PATCHWORKEBSPIKE")
