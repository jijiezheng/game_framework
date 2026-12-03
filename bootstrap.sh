#!/usr/bin/env bash
# 从 devkitPro 官方模板生成 Makefile，并用 pkg-config 补齐 SDL2 静态链接依赖。
# 用法：在 devkitPro MSYS2 终端里执行 bash bootstrap.sh
set -e

PROJ_DIR="$(cd "$(dirname "$0")" && pwd)"
TEMPLATE="$DEVKITPRO/examples/switch/templates/application"

if [ -z "$DEVKITPRO" ]; then
  echo "错误：DEVKITPRO 未设置。请使用开始菜单里的 devkitPro MSYS2 终端。"
  exit 1
fi

if [ ! -f "$TEMPLATE/Makefile" ]; then
  echo "错误：找不到模板 $TEMPLATE"
  echo "请先执行：pacman -S switch-examples"
  exit 1
fi

if ! command -v pkg-config >/dev/null 2>&1; then
  echo "错误：缺少 pkg-config，请执行：pacman -S pkgconf"
  exit 1
fi

cp "$TEMPLATE/Makefile" "$PROJ_DIR/Makefile"

# 展开静态依赖，去掉绝对 -L 路径（Makefile 的 LIBDIRS 已包含）
LIBS_LINE=$(PKG_CONFIG_LIBDIR="$DEVKITPRO/portlibs/switch/lib/pkgconfig" \
  pkg-config --libs --static sdl2 SDL2_image SDL2_ttf SDL2_mixer \
  | sed 's|-L[^ ]*||g' | tr -s ' ')

sed -i "s|^LIBS[[:space:]]*:=[[:space:]]*-lnx|LIBS\t:=\t$LIBS_LINE|" "$PROJ_DIR/Makefile"

# 模板里 ROMFS 默认是注释状态，必须取消注释才会把资源打包进 nro
sed -i 's|^#[[:space:]]*ROMFS[[:space:]]*:=[[:space:]]*romfs|ROMFS\t:=\tromfs|' "$PROJ_DIR/Makefile"

if ! grep -q "SDL2_image" "$PROJ_DIR/Makefile"; then
  echo "警告：LIBS 自动替换失败，请手动确认 Makefile 里的 LIBS"
  exit 1
fi

# 模板自带的 main.c 会和 main.cpp 冲突
rm -f "$PROJ_DIR/source/main.c"

echo "完成。现在执行：make"
echo "产物：$PROJ_DIR/$(basename "$PROJ_DIR").nro"
