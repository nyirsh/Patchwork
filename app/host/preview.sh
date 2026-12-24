#!/bin/sh
# Builds the app's screens on a Mac (CoreText draws the text) and saves them as PNGs in the folder
# given (default: app/build/preview), at 720p, 1080p, 480p, 4:3 and inside the TV safe area.
set -e
cd "$(dirname "$0")/.."
out="${1:-build/preview}"
mkdir -p "$out"
major=$(sed -n "s/^PATCHWORK_VERSION_MAJOR *= *//p" ../config.mk)
minor=$(sed -n "s/^PATCHWORK_VERSION_MINOR *= *//p" ../config.mk)
cc -std=c11 -O2 -Wall -Wextra -DTOML_ERROR_MESSAGES=1 -DPATCHWORK_APP_VERSION="\"$major.$minor\"" \
    -DPATCHWORK_APP_TITLE_ID='"PWRK00001"' -I src -I host -I ../src \
    host/preview.c host/system_host.c host/font_host.c src/app.c src/ui.c src/font.c src/model.c ../src/toml/toml.c \
    -framework CoreText -framework CoreGraphics -framework CoreFoundation -o "$out/preview"
"$out/preview" "$out"
for bmp in "$out"/*.bmp; do
    sips -s format png "$bmp" --out "${bmp%.bmp}.png" >/dev/null && rm "$bmp"
done
echo "Screens in $out"
