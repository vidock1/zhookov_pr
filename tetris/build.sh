#!/usr/bin/env bash
# Build, test and run the project on Linux / macOS / other Unix.
#
#   bash build.sh              build + tests
#   bash build.sh --run        build + tests + run the game
#   bash build.sh --debug      debug build
#   bash build.sh --sdl        also build the windowed SDL2 version (needs libsdl2-dev)
#   bash build.sh --clean      rebuild from scratch
#   bash build.sh --no-tests   skip tests
set -euo pipefail
cd "$(dirname "$0")"

RUN=0; CLEAN=0; TESTS=1; SDL=OFF; CONFIG=Release
for arg in "$@"; do
  case "$arg" in
    --run) RUN=1 ;;
    --clean) CLEAN=1 ;;
    --debug) CONFIG=Debug ;;
    --no-tests) TESTS=0 ;;
    --sdl) SDL=ON ;;
    -h|--help) sed -n '2,10p' "$0"; exit 0 ;;
    *) echo "Unknown option: $arg (see: bash build.sh --help)"; exit 1 ;;
  esac
done

have() { command -v "$1" >/dev/null 2>&1; }

# 1. Check the tools and tell exactly what to install if something is missing.
missing=()
have cmake || missing+=("cmake")
{ have g++ || have clang++; } || missing+=("a C++ compiler (g++ or clang++)")
{ have make || have ninja; } || missing+=("make")
if [ "$SDL" = ON ] && have pkg-config && ! pkg-config --exists sdl2; then missing+=("SDL2 development files (only for --sdl)"); fi
if [ ${#missing[@]} -gt 0 ]; then
  echo "Missing: ${missing[*]}"
  echo
  echo "Install them with one of:"
  echo "  Debian/Ubuntu: sudo apt install build-essential cmake        (+ libsdl2-dev pkg-config for --sdl)"
  echo "  Fedora:        sudo dnf install gcc-c++ make cmake           (+ SDL2-devel for --sdl)"
  echo "  Arch:          sudo pacman -S base-devel cmake               (+ sdl2 for --sdl)"
  echo "  macOS:         xcode-select --install && brew install cmake  (+ sdl2 for --sdl)"
  exit 1
fi

# 2. Configure, build, test.
BUILD_DIR=build
[ "$CLEAN" = 1 ] && rm -rf "$BUILD_DIR"
GENERATOR=()
have ninja && GENERATOR=(-G Ninja)

# Note: the first configuration downloads Lua (internet is required).
cmake -S . -B "$BUILD_DIR" "${GENERATOR[@]}" -DCMAKE_BUILD_TYPE="$CONFIG" -DTETRIS_BUILD_SDL="$SDL"
cmake --build "$BUILD_DIR" -j "$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)"

if [ "$TESTS" = 1 ]; then
  ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

echo "Done: $BUILD_DIR/tetris"
if [ "$RUN" = 1 ]; then
  if [ "$SDL" = ON ]; then "./$BUILD_DIR/tetris_sdl"; else "./$BUILD_DIR/tetris"; fi
fi
