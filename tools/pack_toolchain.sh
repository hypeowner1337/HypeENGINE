#!/bin/bash
# Packs the built toolchain into the workspace, so that a new sandbox unpacks it
# (tools/build.sh does so by itself) instead of building it for half an hour.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="${ROOT:-/var/tmp/xbuild}"
PACK="${PACK:-../toolchain/xsdk-toolchain.tar.zst}"
bash tools/preflight.sh >/dev/null || { echo "toolchain incomplete: nothing to pack"; exit 1; }
mkdir -p "$(dirname "$PACK")"
tar -C "$ROOT" -I 'zstd -15 -T0' -cf "$PACK" --exclude=xsdk/.git --exclude=xsdk/results \
    --exclude=xsdk/tests --exclude=xsdk/docs xsdk-gcc xsdk work/build/gcc.done
ls -lh "$PACK"
