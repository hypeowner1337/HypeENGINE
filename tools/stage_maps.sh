#!/bin/bash
# Add missing example maps AND dependencies, without replacing deployed work.
# No SDK, build, network or user-map migration. Source links are not followed.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SOURCE="${1:-$ROOT/levels}"
DEST="${2:-$ROOT/release/levels}"
SOURCE="${SOURCE%/}"
[ -d "$SOURCE" ] || { echo "Map source missing: $SOURCE" >&2; exit 1; }
mkdir -p "$DEST"
added=0
while IFS= read -r -d '' file; do
  relative="${file#"$SOURCE"/}"
  target="$DEST/$relative"
  if [ ! -e "$target" ] && [ ! -L "$target" ]; then
    mkdir -p "$(dirname "$target")"
    cp -n -- "$file" "$target"
    added=$((added+1))
  fi
done < <(find "$SOURCE" -type f ! -name '*.bak' ! -name '*.tmp' ! -name '*.pyc' -print0)
echo "Maps/assets: $added missing files added; existing deployed files kept."
