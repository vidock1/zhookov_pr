#!/usr/bin/env bash
# One-click web version for Linux / macOS. Installs everything by itself.
# Downloads the Emscripten SDK and Lua (once, into .toolchain), builds the game to
# WebAssembly, starts a local web server and opens the browser.
#
#   bash web.sh              build + serve + open the browser
#   bash web.sh --no-serve   only build (result: build-web/tetris_sdl.html)
#   PORT=9000 bash web.sh    use another port
set -euo pipefail
cd "$(dirname "$0")"

SERVE=1
[ "${1:-}" = "--no-serve" ] && SERVE=0
PORT="${PORT:-8000}"
LUA_VERSION=5.4.7
TOOL=.toolchain

have() { command -v "$1" >/dev/null 2>&1; }
missing=()
have curl || missing+=("curl")
have tar || missing+=("tar")
have python3 || missing+=("python3")
if [ ${#missing[@]} -gt 0 ]; then
  echo "Missing: ${missing[*]}"
  echo "  Debian/Ubuntu: sudo apt install curl tar python3 xz-utils"
  echo "  Fedora:        sudo dnf install curl tar python3 xz"
  echo "  macOS:         brew install python3   (curl and tar are preinstalled)"
  exit 1
fi
mkdir -p "$TOOL"

# 1. Emscripten SDK (portable, inside the project folder).
if [ ! -x "$TOOL/emsdk-main/emsdk" ]; then
  echo "Downloading the Emscripten SDK installer (once)..."
  curl -fL https://github.com/emscripten-core/emsdk/archive/refs/heads/main.tar.gz | tar -xz -C "$TOOL"
fi
if [ ! -f "$TOOL/emsdk-main/upstream/emscripten/emcc" ]; then
  echo "Installing Emscripten (about 1 GB, 5-20 minutes, once). Please wait..."
  "$TOOL/emsdk-main/emsdk" install latest
  "$TOOL/emsdk-main/emsdk" activate latest
fi
# shellcheck disable=SC1091
set +u
source "$TOOL/emsdk-main/emsdk_env.sh" >/dev/null
set -u

# 2. Lua sources.
LUA_SRC="$TOOL/lua-$LUA_VERSION/src"
if [ ! -f "$LUA_SRC/lua.h" ]; then
  echo "Downloading Lua $LUA_VERSION (once)..."
  curl -fL "https://www.lua.org/ftp/lua-$LUA_VERSION.tar.gz" | tar -xz -C "$TOOL"
fi

# 3. Embed the game script (logic/tetris.lua) into a header.
OUT=build-web
GEN="$OUT/generated"
OBJ="$OUT/obj"
mkdir -p "$GEN" "$OBJ/lua"
{
  printf 'static const unsigned char kTetrisLua[] = {'
  od -An -v -tx1 logic/tetris.lua | sed 's/ \([0-9a-f][0-9a-f]\)/0x\1,/g' | tr -d '\n'
  printf '0x00};\n'
} > "$GEN/tetris_lua.h"

# 4. Compile everything to WebAssembly.
echo "Compiling to WebAssembly... (the first build also downloads and builds SDL2, this can take a few minutes)"
LUA_OBJS=()
for f in "$LUA_SRC"/*.c; do
  base=$(basename "$f" .c)
  [ "$base" = lua ] || [ "$base" = luac ] && continue
  [ -f "$OBJ/lua/$base.o" ] || emcc -O2 -w -c "$f" -o "$OBJ/lua/$base.o"
  LUA_OBJS+=("$OBJ/lua/$base.o")
done
INC=(-I src -I "$GEN" -I "$LUA_SRC")
emcc -std=c++17 -O2 -Wall -Wextra -sUSE_SDL=2 "${INC[@]}" -c src/game.cpp -o "$OBJ/game.o"
emcc -std=c++17 -O2 -Wall -Wextra -sUSE_SDL=2 "${INC[@]}" -c src/main.cpp -o "$OBJ/main.o"
em++ -O2 -sUSE_SDL=2 "$OBJ/main.o" "$OBJ/game.o" "${LUA_OBJS[@]}" -o "$OUT/tetris_sdl.html"
cp "$OUT/tetris_sdl.html" "$OUT/index.html"
echo "Done: $OUT/tetris_sdl.html"

[ "$SERVE" = 0 ] && exit 0

# 5. Local web server and the browser.
URL="http://localhost:$PORT/"
echo
echo "The game is running at $URL"
echo "Click on the page once so the keyboard works. Press Ctrl+C here to stop the server."
( sleep 1; xdg-open "$URL" >/dev/null 2>&1 || open "$URL" >/dev/null 2>&1 || true ) &
python3 -m http.server "$PORT" -d "$OUT"
