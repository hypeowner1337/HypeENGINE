#!/bin/bash
# Build only the Xbox title with the owner's PREBUILT XSDK. Never rebuild SDK/FFmpeg.
set -euo pipefail
cd "$(dirname "$0")/.."
export ROOT="${ROOT:-/var/tmp/xbuild}"
BLD="$ROOT/panelka-bld"
for tool in python3 cmake make; do
  command -v "$tool" >/dev/null || {
    echo "Missing host program: $tool. On Windows run SETUP_WINDOWS10.cmd first." >&2
    exit 1
  }
done
python3 - <<'PY'
import re,subprocess,sys
v=subprocess.check_output(['cmake','--version'],text=True).splitlines()[0]
if tuple(map(int,re.search(r'(\d+)\.(\d+)',v).groups()))<(3,25):
 sys.exit('CMake 3.25+ is needed. Use Ubuntu 24.04 in WSL; do NOT rebuild the SDK.')
PY
python3 tools/toolchain.py
# A project extracted to a new Windows folder needs only its APP CMake cache
# refreshed. The fixed SDK prefix and all SDK binaries remain untouched.
if [ -f "$BLD/CMakeCache.txt" ]; then
  PREVIOUS="$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$BLD/CMakeCache.txt")"
  if [ -n "$PREVIOUS" ] && [ "$PREVIOUS" != "$(pwd -P)" ]; then
    echo 'Project path changed: resetting APP CMake metadata only; keeping the ready SDK.'
    rm -f "$BLD/CMakeCache.txt"
    rm -rf "$BLD/CMakeFiles"
  fi
fi
cmake -S . -B "$BLD" -DCMAKE_TOOLCHAIN_FILE="$ROOT/xsdk/cmake/xsdk.cmake" \
      -DXSDK_TOOLCHAIN="$ROOT/xsdk-gcc" -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build "$BLD" -j"${JOBS:-$(nproc)}"
mkdir -p release/levels
cp "$BLD/panelka.xex" release/panelka.xex
# Never overwrite an author's deployed maps during a code rebuild.
bash tools/stage_maps.sh
python3 tools/check_xex.py release/panelka.xex
sha256sum release/panelka.xex
echo 'BUILT release/panelka.xex -- compiler/SDK/FFmpeg were NOT rebuilt.'
