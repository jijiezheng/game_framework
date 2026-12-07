#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"

# 与 Switch Makefile 相同的源文件集合；排除 libnx 后端，加入 Web 后端。
SOURCES=()
for dir in source source/core source/manifest source/platform source/gamepack; do
    for file in "$dir"/*.cpp; do
        [ -f "$file" ] || continue
        case "$file" in
            source/platform/switch_backend.cpp) continue ;;
            source/main.cpp) continue ;;  # 见下方 shim 暂存说明
        esac
        SOURCES+=("$file")
    done
done
SOURCES+=("source/platform/web_backend.cpp")

PACK_ROOT="${1:-${PACK_ROOT:-gamepack_sd/game_dev}}"
if [ ! -d "$PACK_ROOT" ]; then
    PACK_ROOT="examples/sample_gamepack"
fi
if [ ! -d "$PACK_ROOT" ]; then
    echo "build_web.sh: no gamepack found (tried gamepack_sd/game_dev and examples/sample_gamepack)" >&2
    exit 1
fi

# main.cpp 用引号形式 #include "platform/switch_backend.h"：编译器先搜包含文件
# 自身所在目录，-Iweb/shim 会被 source/platform/switch_backend.h 抢先命中。
# 把 main.cpp 与 shim 头一起暂存到同一目录，确保 Web 后端被选中；其余源文件仍
# 从原路径编译。
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$STAGE/platform"
cp web/shim/platform/switch_backend.h "$STAGE/platform/switch_backend.h"
cp source/main.cpp "$STAGE/main.cpp"
SOURCES+=("$STAGE/main.cpp")

mkdir -p web
emcc "${SOURCES[@]}" \
    -Iweb/shim -Isource -Iinclude \
    -std=c++11 -fno-exceptions -fno-rtti -O2 \
    -sUSE_SDL=2 -sUSE_SDL_IMAGE=2 -sSDL2_IMAGE_FORMATS='["png"]' \
    -sUSE_SDL_TTF=2 -sUSE_SDL_MIXER=2 \
    -sASYNCIFY=1 -sALLOW_MEMORY_GROWTH=1 \
    -sEXPORTED_RUNTIME_METHODS='["FS","ccall","cwrap"]' \
    --preload-file "$PACK_ROOT@/sdmc:/game_dev" \
    --shell-file web_shell.html \
    -o web/index.html

# emcc 以输出名为前缀生成 index.js/wasm/data；再复制成约定的 game.* 名称，
# Task 7 的 web_shell.html 直接生成同一份 web/index.html。
cp web/index.js web/game.js
cp web/index.wasm web/game.wasm
cp web/index.data web/game.data

# 若打包器不接受带冒号的 --preload-file 目标路径：web_shell.html 的
# Module.preRun 已兜底创建 /sdmc: 与 /romfs: 目录；逐文件 FS.writeFile 退路
# 待 emcc 实测后再决定是否需要。
