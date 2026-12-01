#!/usr/bin/env bash
# Build the browser version of Tower Dash with Emscripten (C++ -> WebAssembly).
# Output goes to web/dist; serve that folder over HTTP to play
# (for example: python -m http.server -d web/dist).
#
# The game sources are compiled unchanged against web/sfml-shim, a small
# SFML 3 stand-in implemented with SDL2, WebGL2, SDL_ttf and SDL_mixer.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT=web/dist
mkdir -p "$OUT"

em++ -std=c++17 -O2 -fexceptions \
  src/*.cpp web/sfml-shim/shim.cpp \
  -I web/sfml-shim/include \
  -sUSE_SDL=2 -sUSE_SDL_IMAGE=2 -sSDL2_IMAGE_FORMATS='["png"]' -sUSE_SDL_TTF=2 -sUSE_SDL_MIXER=2 \
  -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 \
  -sALLOW_MEMORY_GROWTH=1 \
  -sINVOKE_RUN=0 \
  -sEXPORTED_RUNTIME_METHODS='["callMain"]' \
  -sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE='["$UTF8ToString"]' \
  --preload-file assets --preload-file levels \
  --shell-file web/shell.html \
  -o "$OUT/index.html"

echo "Built $OUT/index.html"
