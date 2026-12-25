#!/bin/bash
# Called by the Windows launcher. Installs host PACKAGES only when Setup is chosen.
set -euo pipefail
cd "$(dirname "$0")/../.."
case "${1:-check}" in
  setup)
    if [ "$(id -u)" != 0 ]; then
      echo 'Setup needs Linux root; use SETUP_WINDOWS10.cmd.' >&2; exit 1
    fi
    if ! command -v apt-get >/dev/null; then
      echo 'Automatic host setup supports Ubuntu/Debian. Choose Ubuntu-24.04.' >&2; exit 1
    fi
    echo 'Installing ordinary Ubuntu host packages, NOT building GCC, XSDK or FFmpeg.'
    export DEBIAN_FRONTEND=noninteractive
    apt-get update
    apt-get install -y --no-install-recommends cmake make python3 zstd libstdc++6 libzstd1
    echo 'Host packages ready.'
    ;;
  check|prepare)
    command -v python3 >/dev/null || { echo 'Run SETUP_WINDOWS10.cmd first.'; exit 1; }
    if [ "$1" = prepare ]; then python3 tools/toolchain.py; else python3 tools/toolchain.py --check; fi
    python3 - <<'PY'
import re,subprocess,sys
text=subprocess.check_output(['cmake','--version'],text=True).splitlines()[0]
print(text)
if tuple(map(int,re.search(r'(\d+)\.(\d+)',text).groups()))<(3,25):
 sys.exit('CMake 3.25+ required. Install/select Ubuntu-24.04; do NOT rebuild XSDK.')
PY
    ;;
  build)
    mkdir -p logs
    bash tools/build.sh 2>&1 | tee logs/build-linux.txt
    ;;
  *) echo 'Use setup, prepare, check or build.' >&2; exit 2;;
esac
