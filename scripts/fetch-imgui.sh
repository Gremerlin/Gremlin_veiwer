#!/usr/bin/env bash
# Скачивает Dear ImGui (GUI-библиотека для панели управления) в tools/imgui.
# Исходники компилируются вместе с проектом (таргет imgui в CMakeLists.txt);
# в git не попадают — tools/ игнорируется, как и портативный CMake.
# Запускать один раз перед первой сборкой: ./scripts/fetch-imgui.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/tools/imgui"
if [[ -f "$DEST/imgui.h" ]]; then
  echo "ImGui already at $DEST"
  exit 0
fi
# Версия зафиксирована: сборка воспроизводима, API бэкендов стабилен.
VER=1.91.6
ARCHIVE="imgui-${VER}.tar.gz"
URL="https://github.com/ocornut/imgui/archive/refs/tags/v${VER}.tar.gz"
mkdir -p "$ROOT/tools"
echo "Downloading $URL"
curl -L --fail -o "$ROOT/tools/$ARCHIVE" "$URL"
tar -xzf "$ROOT/tools/$ARCHIVE" -C "$ROOT/tools"
mv "$ROOT/tools/imgui-${VER}" "$DEST"
rm -f "$ROOT/tools/$ARCHIVE"
echo "Installed $DEST (Dear ImGui v${VER})"
