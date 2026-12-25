#!/bin/bash
# Read-only check: ready compiler binaries, SDK artifacts and host shared libs.
set -euo pipefail
cd "$(dirname "$0")/.."
command -v python3 >/dev/null || { echo 'python3 missing; run SETUP_WINDOWS10.cmd.' >&2; exit 1; }
python3 tools/toolchain.py --check
