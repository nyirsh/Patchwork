#!/bin/sh
# Builds scetool-host from the libscetool-go checkout given (default: next to Patchwork), into the
# gitignored dumps/eboot-spike/host. Run from Patchwork's root.
set -eu
SCETOOL=${1:-../libscetool-go/scetool}
OUT=dumps/eboot-spike/host
mkdir -p "$OUT"
for f in aes.c sha1.c; do cc -O2 -w -c "$SCETOOL/$f" -o "$OUT/${f%.c}.o"; done
for f in aes_omac bn ec ecdsa frontend keys list main mt19937 np rvk sce self spp tables util; do
  c++ -O2 -w -fpermissive -x c++ -c "$SCETOOL/$f.cpp" -o "$OUT/$f.o"
done
cc -O2 -Wall -c experiments/eboot-spike/host/scetool-host.c -o "$OUT/scetool-host.o"
cc -O2 -Wall -Wextra -c experiments/eboot-spike/src/hook.c -o "$OUT/hook.o"
c++ -o "$OUT/scetool-host" "$OUT"/*.o -lz
