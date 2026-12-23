#!/bin/sh
# Builds and runs Patchwork's tests on this computer. Needs a C compiler (cc); no PS3 SDK.
set -e
cd "$(dirname "$0")"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

CFLAGS="-std=c99 -Wall -Wextra -g -fsanitize=address,undefined -I ../src"

failed=0
# Without TOML_ERROR_MESSAGES, as the plugin is built
cc $CFLAGS -o "$out/toml" test_toml.c ../src/toml/toml.c
"$out/toml" || failed=1

cc $CFLAGS -o "$out/release" test_release.c ../src/release.c
"$out/release" || failed=1
exit $failed
