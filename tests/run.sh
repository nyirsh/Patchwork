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

# The app's files (app/src/model.c): a game's config, the saved servers, PARAM.SFO, AutoDiscover.
# With TOML_ERROR_MESSAGES, as the app is built: it shows why a config can't be read
cc $CFLAGS -DTOML_ERROR_MESSAGES=1 -o "$out/app_model" ../app/tests/test_model.c ../app/src/model.c ../src/toml/toml.c
"$out/app_model" || failed=1
exit $failed
