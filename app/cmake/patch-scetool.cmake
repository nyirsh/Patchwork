# Makes libscetool-go's scetool (DIR) build and work on the PPU. Run once, by FetchContent, on its
# downloaded copy. Each change must find its text: a scetool that moved on stops the build here
#
#  - Endianness: scetool keys its byte swaps on LITTLE_ENDIAN, which newlib also defines (as 1234), so
#    they're keyed on SCETOOL_LITTLE_ENDIAN, set on little-endian hosts only
#  - Its s8...u64 typedefs clash with ppu-types.h's: on the PPU they come from there
#  - A bug on every host: _sce_encrypt_header encrypts the metadata info with the keyset's own riv as
#    the CBC IV, which CBC overwrites. The next SELF of that key revision decrypted in the same process
#    then comes out as garbage (the app decrypts its result again, as a check). A copy is used, as the
#    decrypt does
if(NOT DIR)
  message(FATAL_ERROR "patch-scetool.cmake: set DIR to scetool's folder")
endif()

function(replace file from to)
  file(READ "${DIR}/${file}" text)
  string(FIND "${text}" "${from}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "patch-scetool.cmake: not found in ${file}: ${from}")
  endif()
  string(REPLACE "${from}" "${to}" text "${text}")
  file(WRITE "${DIR}/${file}" "${text}")
endfunction()

replace(types.h
  "#if defined(__x86_64__) || defined(__aarch64__)\n#ifndef LITTLE_ENDIAN\n#define LITTLE_ENDIAN 1\n#endif // ifndef\n#else"
  "#if defined(__x86_64__) || defined(__aarch64__)\n#define SCETOOL_LITTLE_ENDIAN 1\n#elif defined(__PPU__)\n#else")
replace(types.h "#ifdef LITTLE_ENDIAN" "#ifdef SCETOOL_LITTLE_ENDIAN")
replace(types.h "\ttypedef char s8;"
  "#if defined(__PPU__)\n#ifdef __cplusplus\n}\n#endif\n#include <ppu-types.h>\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n#else\n\ttypedef char s8;")
replace(types.h "\ttypedef unsigned int u32;\n" "\ttypedef unsigned int u32;\n#endif\n")
replace(types.h "#if defined(_WIN32) && defined(_MSC_VER)" "#if defined(__PPU__)\n#elif defined(_WIN32) && defined(_MSC_VER)")
replace(sce.cpp "AES_ENCRYPT, sizeof(metadata_info_t), ks->riv, ptr, ptr);"
  "AES_ENCRYPT, sizeof(metadata_info_t), (memcpy(iv, ks->riv, 0x10), iv), ptr, ptr);")
