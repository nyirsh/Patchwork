#!/bin/sh
# zlib 1.3.1's sources, checked, into dumps/eboot-spike (PS3DK has no zlib). Run from Patchwork's root.
set -eu
OUT=dumps/eboot-spike
mkdir -p "$OUT"
[ -d "$OUT/zlib-1.3.1" ] && exit 0
curl -fsSL -o "$OUT/zlib-1.3.1.tar.gz" https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
echo "9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23  $OUT/zlib-1.3.1.tar.gz" | shasum -a 256 -c
tar -xzf "$OUT/zlib-1.3.1.tar.gz" -C "$OUT"
rm "$OUT/zlib-1.3.1.tar.gz"
