#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/tools/cmake"
if [[ -x "$DEST/bin/cmake" ]]; then
  echo "CMake already at $DEST/bin/cmake"
  "$DEST/bin/cmake" --version | head -1
  exit 0
fi
VER=3.31.6
ARCHIVE="cmake-${VER}-linux-x86_64.tar.gz"
URL="https://github.com/Kitware/CMake/releases/download/v${VER}/${ARCHIVE}"
mkdir -p "$ROOT/tools"
echo "Downloading $URL"
curl -L --fail -o "$ROOT/tools/$ARCHIVE" "$URL"
tar -xzf "$ROOT/tools/$ARCHIVE" -C "$ROOT/tools"
mv "$ROOT/tools/cmake-${VER}-linux-x86_64" "$DEST"
rm -f "$ROOT/tools/$ARCHIVE"
echo "Installed $DEST/bin/cmake"
"$DEST/bin/cmake" --version | head -1
