#!/bin/bash
# Cross-build the Windows x64 editor with an existing MinGW-w64 installation.
# This is a PC compiler, not the Xbox XSDK compiler.
set -euo pipefail
cd "$(dirname "$0")/.."
CC="${WIN_CC:-x86_64-w64-mingw32-gcc}"
OUT="${EDITOR_OUT:-/var/tmp/xbuild/panelka-editor-win}"
if ! command -v "$CC" >/dev/null; then
  echo "MinGW-w64 compiler missing: $CC. Set WIN_CC or use editor/build_windows.cmd on Windows." >&2
  exit 1
fi
cmake -S . -B "$OUT" -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER="$CC" \
      -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build "$OUT" -j"${JOBS:-2}"
mkdir -p release/levels
cp "$OUT/PanelkaEditor.exe" release/PanelkaEditor.exe
cp "$OUT/PanelkaTexture.exe" release/PanelkaTexture.exe
bash tools/stage_maps.sh
echo "WINDOWS TOOLS: release/PanelkaEditor.exe + release/PanelkaTexture.exe (no Xbox rebuild involved)"
