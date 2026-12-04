# Switch Homebrew 骨架

SDL2 + C++ 的最小可运行项目，产物是 `.nro`，通过 hbmenu 在自制固件机上运行。

## 目录

```
source/main.cpp   程序入口
romfs/            只读资源目录（会被打包进 nro）
bootstrap.sh      从官方模板生成 Makefile
```

## 使用

```bash
# 在 devkitPro MSYS2 终端中
cd /f/ai/game_dev
bash bootstrap.sh
make
```

## 验证样例包

仓库内的 `examples/sample_gamepack/` 是一个只用于验证加载契约的极简游戏包（详见 `docs/galgame-authoring-guide.md` 的“样例资源包”一节）。两条可重复执行的验证命令：

```bash
# host 冒烟验证（仓库根目录）
cmake --build tests/build -j 4 && ./tests/build/core_tests.exe
# Switch 样例包打包
make clean && make ROMFS=examples/sample_gamepack
```

Switch 打包必须走 devkitPro 自己的 MSYS2 shell（见下）。`ROMFS` 只覆盖本次构建的 RomFS 源目录，`romfs/` 仍只保留 `.gitkeep`，构建后工作区保持干净；恢复默认产物只需 `make clean && make`。host 测试需先导出 MSVC 的 `INCLUDE` / `LIB`（cmd 里可直接用 “x64 Native Tools Command Prompt”）。

## 部署到 Switch

拷贝到 SD 卡：

```
sd:/switch/hbdemo.nro
```

或者无线推送（Switch 的 hbmenu 里先启动 netloader）：

```bash
nxlink -a <Switch的IP> /f/ai/game_dev/game_dev.nro
```

## 调试点

- 游戏中 `+` 返回标题，菜单中 `+` 退出
- 摇杆或十字键移动方块
- 想看 `printf` 输出时用 `nxlink -s`，并把 `nxlinkStdio()` 加到 `main` 开头

## 注意

- 如果 `make` 报 Makefile 语法错误，说明模板版本差异，直接用 `$DEVKITPRO/examples/switch/graphics/sdl2/Makefile` 覆盖对比
- SDL2 头文件引用路径必须是 `<SDL2/SDL.h>`

## 已知坑（重要）

### 1. 固件 20.x 上按键无响应

`libnx 4.12.0` 在固件 20.5.0 上，`hidInitialize()` 之后**不会自动设置支持的手柄类型**，导致系统不向进程分配任何 npad，表现为所有按键读取恒为 0。

必须在 `padInitializeDefault` 之前显式调用：

```c
hidInitialize();
hidSetSupportedNpadStyleSet(0x1FF);   // 声明支持全部手柄类型
padInitializeDefault(&pad);
```

### 2. hbmenu 启动方式

相册（Album）进入的 hbmenu 运行在 `LibraryApplet` 模式，HID 权限不完整。必须用 **按住 R 键点开任意已安装游戏** 的方式进入，这样 homebrew 才以 `Application` 模式运行。

### 3. devkitPro 安装（国内网络）

- Windows 安装器在 `devkitPro/installer` 仓库，不在 `devkitPro/pacman`
- `pkg.devkitpro.org` 会按 User-Agent 拦截，需在 `pacman.conf` 用 `XferCommand` 固定浏览器 UA

## 按键常量参考

| 常量 | 按键 |
|---|---|
| `HidNpadButton_A/B/X/Y` | 右面四键 |
| `HidNpadButton_L/R/ZL/ZR` | 肩键 |
| `HidNpadButton_Plus/Minus` | + / - |
| `HidNpadButton_Up/Down/Left/Right` | 十字键 |
| `HidNpadButton_StickL/StickR` | 摇杆按下 |
| `HidNpadButton_Home` | Home（系统占用，通常读不到） |

