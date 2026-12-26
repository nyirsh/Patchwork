# The Patchwork app (patchwork-app.pkg): installs the plugin, patches the games' EBOOTs to load it, keeps
# the servers and sets the plugin's server, lobby password and update check. Built with PS3DK's CMake
# helpers (ps3-self), as vitals' app is, carrying the patchwork-signed.sprx built by the Makefile above
# (make app does both).
cmake_minimum_required(VERSION 3.20)
project(patchwork-app C CXX)

include(ps3-self)

# The app's version is the plugin's (config.mk): ##.## in its PARAM.SFO
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../config.mk" version_lines REGEX "^PATCHWORK_VERSION_(MAJOR|MINOR) = ")
foreach(line IN LISTS version_lines)
  if(line MATCHES "^PATCHWORK_VERSION_(MAJOR|MINOR) = ([0-9]+)")
    set(PATCHWORK_VERSION_${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
  endif()
endforeach()
if(NOT DEFINED PATCHWORK_VERSION_MAJOR OR NOT DEFINED PATCHWORK_VERSION_MINOR)
  message(FATAL_ERROR "No PATCHWORK_VERSION_MAJOR and PATCHWORK_VERSION_MINOR in ../config.mk")
endif()
if(PATCHWORK_VERSION_MAJOR GREATER 99 OR PATCHWORK_VERSION_MINOR GREATER 99)
  message(FATAL_ERROR "PARAM.SFO takes versions up to 99.99")
endif()
set(PATCHWORK_APP_VERSION "${PATCHWORK_VERSION_MAJOR}.${PATCHWORK_VERSION_MINOR}")
string(LENGTH "${PATCHWORK_VERSION_MAJOR}" major_digits)
string(LENGTH "${PATCHWORK_VERSION_MINOR}" minor_digits)
set(sfo_major "${PATCHWORK_VERSION_MAJOR}")
set(sfo_minor "${PATCHWORK_VERSION_MINOR}")
if(major_digits EQUAL 1)
  set(sfo_major "0${sfo_major}")
endif()
if(minor_digits EQUAL 1)
  set(sfo_minor "0${sfo_minor}")
endif()
set(PATCHWORK_APP_SFO_VERSION "${sfo_major}.${sfo_minor}")

# The Vita app's title ID: another console, so no clash
set(PATCHWORK_APP_TITLE_ID "PWRK00001")
set(PATCHWORK_APP_CONTENT_ID "UP0001-${PATCHWORK_APP_TITLE_ID}_00-PATCHWORKLBP0PS3")

# The package's other files: the signed plugin in USRDIR, and the XMB's background. Copied again when
# the plugin changes (configure_file re-runs CMake for it)
set(PLUGIN "${CMAKE_CURRENT_SOURCE_DIR}/../patchwork-signed.sprx" CACHE FILEPATH "The signed plugin the app carries")
if(NOT EXISTS "${PLUGIN}")
  message(FATAL_ERROR "No ${PLUGIN}: build the plugin first (make, in the folder above), or use make app")
endif()
set(STAGING "${CMAKE_CURRENT_BINARY_DIR}/pkg_files")
configure_file("${PLUGIN}" "${STAGING}/USRDIR/patchwork.sprx" COPYONLY)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/pkg/PIC1.PNG" "${STAGING}/PIC1.PNG" COPYONLY)
# The licences of what's built in (LICENSE.md says which is whose), to go with the program
foreach(LICENSE LICENSE.md LICENSE-GPL-2.0.txt LICENSE-SPRXPatcher LICENSE-zlib.txt LICENSE-PS3DK.txt)
  configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${LICENSE}" "${STAGING}/USRDIR/licenses/${LICENSE}" COPYONLY)
endforeach()
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE.md" "${STAGING}/USRDIR/licenses/LICENSE-GPL-3.0-plugin.md" COPYONLY)

# Patching EBOOTs on the PS3 takes scetool, built for the PPU, and zlib (PS3DK has none). scetool comes
# from libscetool-go (Refresher's), at a pinned commit: its files.h carries the PS3's keys, which this
# repository never does, so they're only in the build folder and the app built from it.
# patch-scetool.cmake makes it build and work on the PPU
include(FetchContent)
FetchContent_Declare(libscetool
  URL https://github.com/HugeSpaceship/libscetool-go/archive/69ac984aec8893fc22adfb799c096bf7df062f8e.tar.gz
  URL_HASH SHA256=3d2c2f0f948c9d829a1c1d2202945acacd7b44d94bce4fb774473d7c6561d285
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  PATCH_COMMAND ${CMAKE_COMMAND} -DDIR=<SOURCE_DIR>/scetool -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch-scetool.cmake
  # Sources only: nothing of theirs is added to this build
  SOURCE_SUBDIR none)
FetchContent_Declare(zlib
  URL https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
  URL_HASH SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR none)
FetchContent_MakeAvailable(libscetool zlib)

set(ZLIB_SOURCES adler32.c compress.c crc32.c deflate.c infback.c inffast.c inflate.c inftrees.c trees.c
  uncompr.c zutil.c)
list(TRANSFORM ZLIB_SOURCES PREPEND "${zlib_SOURCE_DIR}/")
add_library(z STATIC ${ZLIB_SOURCES})
target_include_directories(z PUBLIC "${zlib_SOURCE_DIR}")
target_compile_options(z PRIVATE -O2 -w)

# scetool's headers include its own copy of zlib.h: zlib's comes first
set(SCETOOL_DIR "${libscetool_SOURCE_DIR}/scetool")
set(SCETOOL_SOURCES aes.c sha1.c aes_omac.cpp bn.cpp ec.cpp ecdsa.cpp frontend.cpp keys.cpp list.cpp main.cpp
  mt19937.cpp np.cpp rvk.cpp sce.cpp self.cpp spp.cpp tables.cpp util.cpp)
list(TRANSFORM SCETOOL_SOURCES PREPEND "${SCETOOL_DIR}/")
add_library(scetool STATIC ${SCETOOL_SOURCES})
target_include_directories(scetool BEFORE PRIVATE "${zlib_SOURCE_DIR}")
target_include_directories(scetool PRIVATE "${SCETOOL_DIR}")
target_compile_options(scetool PRIVATE -O2 -w -fpermissive -fno-exceptions -fno-asynchronous-unwind-tables)
target_link_libraries(scetool PUBLIC z)

add_executable(patchwork-app
  src/main.c
  src/app.c
  src/ui.c
  src/font.c
  src/font_ps3.c
  src/platform_ps3.c
  src/system_ps3.c
  src/model.c
  src/eboot_ps3.c
  src/hook.c
  # The plugin's own config parser: the app reads a game's config as the plugin does
  ../src/toml/toml.c
)
target_include_directories(patchwork-app PRIVATE src ../src)
target_compile_features(patchwork-app PRIVATE c_std_11)
# Optimised: the screens are drawn in software, at 1080 on a 1080 TV
target_compile_options(patchwork-app PRIVATE -O2 -Wall -Wextra -fno-asynchronous-unwind-tables -fno-unwind-tables)
if(PATCHWORK_WERROR)
  target_compile_options(patchwork-app PRIVATE -Werror)
endif()
target_compile_definitions(patchwork-app PRIVATE
  PATCHWORK_APP_VERSION="${PATCHWORK_APP_VERSION}"
  PATCHWORK_APP_TITLE_ID="${PATCHWORK_APP_TITLE_ID}"
  TOML_ERROR_MESSAGES=1)
target_link_libraries(patchwork-app PRIVATE
  scetool
  http_util_stub http_stub ssl_stub net_stub fontFT_stub font_stub fs_stub sysmodule_stub io_stub sysutil_stub
  gcm_sys rsx io sysutil rt lv2 m)

# scetool is C++: linked with its runtime
set_target_properties(patchwork-app PROPERTIES LINKER_LANGUAGE CXX)

ps3_add_self(patchwork-app)
configure_file(pkg/sfo.xml.in "${CMAKE_CURRENT_BINARY_DIR}/sfo.xml" @ONLY)
ps3_add_pkg(patchwork-app
  TITLE "Patchwork"
  CONTENTID "${PATCHWORK_APP_CONTENT_ID}"
  ICON "${CMAKE_CURRENT_SOURCE_DIR}/pkg/ICON0.PNG"
  SFOXML "${CMAKE_CURRENT_BINARY_DIR}/sfo.xml"
  PKGFILES "${STAGING}")
