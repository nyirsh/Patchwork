#!/bin/sh
# Builds PSL1GHT's make_sprx and installs it as <prefix>/bin/psl1ght-make_sprx. Patchwork is signed
# with it because it can sign a module with a game's auth ID (--game), which PS3DK's make_sprx can't.
# Debian or Ubuntu (the nyirsh/vitals-ps3-sdk image is Ubuntu), as root.
#
#   scripts/install-make-sprx.sh [prefix]     default prefix: /usr/local
set -eu

# Pinned so the signing doesn't change under us: PSL1GHT's nightly-2026-12-18, the first with --game
PSL1GHT_COMMIT=280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca

prefix="${1:-/usr/local}"

if command -v apt-get >/dev/null 2>&1; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends \
        ca-certificates git gcc libc6-dev libgmp-dev libssl-dev zlib1g-dev >/dev/null
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

git -C "$work" init -q
git -C "$work" fetch -q --depth 1 https://github.com/ps3dev/PSL1GHT.git "$PSL1GHT_COMMIT"
git -C "$work" checkout -q FETCH_HEAD -- tools/geohot

# What PSL1GHT's tools/geohot/Makefile does for make_sprx
gcc -O2 -w -DSPRX "$work/tools/geohot/make_self.c" -o "$work/make_sprx" -lgmp -lcrypto -lz

mkdir -p "$prefix/bin"
install -m 755 "$work/make_sprx" "$prefix/bin/psl1ght-make_sprx"
echo "psl1ght-make_sprx is in $prefix/bin"
