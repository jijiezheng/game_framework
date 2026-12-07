#!/usr/bin/env bash
set -e
test -f web/index.html
test -f web/game.js
test -f web/game.wasm
test -f web/game.data
grep -q "emscripten" web/game.js
grep -q "Module" web/game.js
