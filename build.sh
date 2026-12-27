#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
BIN="$HOME/.local/opt/llvm-mingw/bin"

mkdir -p "$SCRIPT_DIR/build"

BASE_VER="$(tr -d '[:space:]' < "$SCRIPT_DIR/VERSION" 2>/dev/null || echo 0.1.0)"
BRANCH="$(git -C "$SCRIPT_DIR" rev-parse --abbrev-ref HEAD 2>/dev/null || true)"
EXACT_TAG="$(git -C "$SCRIPT_DIR" describe --tags --exact-match 2>/dev/null || true)"
if [ -n "$EXACT_TAG" ]; then
  APP_VER="$EXACT_TAG"
elif [ "$BRANCH" = "main" ] || [ -z "$BRANCH" ]; then
  APP_VER="v${BASE_VER}"
else
  SHORT_SHA="$(git -C "$SCRIPT_DIR" rev-parse --short HEAD 2>/dev/null || echo dev)"
  APP_VER="v${BASE_VER}+${SHORT_SHA}"
fi
echo "Building clock-pato ${APP_VER}"

if [ ! -f "$SCRIPT_DIR/clock_pato.ico" ]; then
  python3 "$SCRIPT_DIR/generate_icon.py"
fi

IFS='.' read -r VER_MAJOR VER_MINOR VER_PATCH <<< "${BASE_VER%%-*}"
VER_MAJOR="${VER_MAJOR:-0}"
VER_MINOR="${VER_MINOR:-1}"
VER_PATCH="${VER_PATCH:-0}"

for target in \
  "aarch64-w64-mingw32:clock-pato-arm64.exe" \
  "x86_64-w64-mingw32:clock-pato-x64.exe"; do
  TRIPLE="${target%%:*}"
  OUT="${target##*:}"
  if [ -x "$BIN/${TRIPLE}-clang" ]; then
    RES="$SCRIPT_DIR/build/clock_pato_${TRIPLE}.res"
    "$BIN/${TRIPLE}-windres" \
      -DVER_MAJOR="$VER_MAJOR" -DVER_MINOR="$VER_MINOR" -DVER_PATCH="$VER_PATCH" \
      "$SCRIPT_DIR/clock_pato.rc" -O coff -o "$RES"
    "$BIN/${TRIPLE}-clang" -O2 -Wall -Wextra -mwindows -municode -DUNICODE -D_UNICODE \
      -DAPP_VERSION="L\"${APP_VER}\"" \
      "$SCRIPT_DIR/clock_pato.c" "$RES" \
      -ldwmapi -luxtheme -lgdi32 -luser32 -lshell32 -ladvapi32 -lpowrprof -lcomctl32 -lole32 -loleaut32 -luuid -lpdh -lwinhttp \
      -o "$SCRIPT_DIR/build/$OUT"
    rm -f "$RES"
  fi
done

ls -lh "$SCRIPT_DIR/build/"*.exe
