#!/bin/bash
# Native host only. Never invokes XSDK setup. OUT may select a sanitizer build.
set -euo pipefail
cd "$(dirname "$0")/../.."
OUT="${OUT:-/var/tmp/xbuild/hostbuild}"
cmake -S . -B "$OUT" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_FLAGS="${EXTRA_CFLAGS:-}"
cmake --build "$OUT" -j"${JOBS:-2}"
ctest --test-dir "$OUT" --output-on-failure
if [ "${SHOTS:-1}" = 1 ]; then
  mkdir -p "$OUT/shots"
  "$OUT/panelka-host" shots "$OUT/shots"
  python3 tools/host/to_png.py "$OUT"/shots/*.ppm
fi
echo "HOST BUILD OK: $OUT/panelka-host"
