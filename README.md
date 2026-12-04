# 通用 Galgame 框架 v3.1

跨平台 Galgame 运行时框架。**框架与游戏内容解耦**：编译产物 `.nro` 只含引擎代码，不含任何剧本、图片、音频或字体；游戏以独立资源包的形式在运行时加载。换游戏只需替换 SD 卡上的包目录，框架程序不动。

当前目标平台是 Nintendo Switch（libnx + SDL2）；core / presentation / shell 三层零平台头，桌面与 Web 后端尚未实现。

---

## 1. 架构

```
游戏包（SD 卡 / RomFS，外部数据）
  manifest.json  →  包自我介绍：标题、剧本入口、字体、资源映射、版本要求
  content 透传   →  core 只序列化 content_raw，不解析任何游戏字段
        ↓  IResourceProvider / pack_index 路径解析
shell（标题 / 菜单 / 设置 / 存档 UI）     零平台头
presentation（逐字 / 立绘 / CG / 淡入淡出 / 语音 / cue 调度）  零平台头
core（State / Node / Transition / Guard / Effect / 确定性状态机）  零平台头
        ↓
platform（SwitchBackend：唯一 include <switch.h> 的运行时实现）
```

契约规范见 `docs/framework-game-contract.md`；开发指南见 `docs/galgame-authoring-guide.md`。

**关键约定**：

- C++11，`-fno-exceptions -fno-rtti`；错误用 `Status` 码 + 输出参数，不用异常
- 容器用 `std::map` / `std::set`；出边排序 `(-priority, decl_index)`
- v3.1 `content` 只接受 `scene` / `audio` / `media` / `dialogue` / `interaction` / `systemFlags`；解析器忽略未知字段，**不回退映射旧字段**
- 存档按包隔离：`packs/<pack_id>/` 前缀；设置用无前缀全局键

---

## 2. 目录结构

```
source/
  main.cpp               平台组装、容器根探测、主循环
  core/                  状态机核心（不 include 平台头）
  presentation/          content.h / cue.h / stage.h / typewriter.h / background_fade.h …
  shell/                 pack_index.h（scheme 感知路径解析）/ shell.h
  shellview.*            标题菜单渲染（可选图片背景）
  vnview.*               游戏内表现层（逐字 / 立绘 / 语音）
  manifest/              manifest.json 解析
  gamepack/              包加载
  platform/              PlatformBackend 接口与 Switch 实现
examples/sample_gamepack/  仓库内极简样例包（仅验证加载契约，非游戏内容）
docs/                     契约 / 开发指南 / 真机验证清单 / 交接文档 / Superpowers 设计稿
romfs/                    默认构建只保留 .gitkeep，不含游戏数据
tests/                    host 单测（test_main.cpp 直接 include 新增测试）
tools/                    辅助小工具
```

`gamepack_sd/` 是从外部真实素材组装的运行时交付物，可重建、不入库（见 `docs/switch-verification-checklist.md` 附 B）。

---

## 3. 构建与测试

```bash
# Switch：唯一可靠入口（devkitPro 自带 MSYS2 shell）
build.bat
# 等价于：
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"

# host 单测：从仓库根运行，先导出 MSVC 的 INCLUDE / LIB
cmake --build tests/build -j 4 && ./tests/build/core_tests.exe
```

当前基线：host **220/220** 通过；Switch 默认构建 EXIT=0；`romfs/` 只有 `.gitkeep`。样例包打包验证用 `make clean && make ROMFS=examples/sample_gamepack`，验证完 `make clean && make` 恢复。

> 剧本/资源变更后必须 `make clean && make`——增量 make 检测不到 romfs 内容变化，会继续打包旧数据。

---

## 4. 部署（解耦）

两个交付物都要拷到 SD 卡：

| 交付物 | 来源 | SD 卡位置 |
| --- | --- | --- |
| 纯框架程序 | `game_dev-framework.nro`（约 10.7 MB） | `sd:/switch/game_dev.nro` |
| 独立游戏包 | `gamepack_sd/game_dev/`（约 37 MB） | `sd:/game_dev/`（整个目录） |

框架启动探测 `sdmc:/game_dev/packs/index.json`：存在则用 SD 卡包，否则回退 RomFS 内置包。日志 `G4 PACK_ROOT ...` 写明实际根。包内资源路径相对包根；`sdmc:` / `romfs:` 等带 scheme 的绝对 URI 原样使用，不做二次拼接。

完整真机验收步骤（解耦、画面、BGM/SE/语音、存档恢复）见 `docs/switch-verification-checklist.md`。

---

## 5. 按键与真机须知

- **A**：确认 / 推进；**B**：跳到本节点末页；**↑/↓**：选项
- **+**：游戏中返回标题；其他界面退出应用；**X**：游戏中打开存档
- 必须从 hbmenu **按住 R 键点开已安装游戏**进入（Application 模式）。从相册图标进入是 LibraryApplet 模式，HID 权限不完整，按键与存档会异常
- 固件 20.x + libnx 4.12.0 需在 `padInitializeDefault` 前显式 `hidSetSupportedNpadStyleSet(0x1FF)`，否则按键恒为 0
- 国内网络安装 devkitPro：Windows 安装器在 `devkitPro/installer` 仓库；`pkg.devkitpro.org` 按 UA 拦截，需在 `pacman.conf` 用 `XferCommand` 固定浏览器 UA

---

## 6. 文档索引

| 文档 | 用途 |
| --- | --- |
| `docs/framework-game-contract.md` | 框架—游戏契约：manifest schema、content 透传、版本兼容矩阵 |
| `docs/galgame-authoring-guide.md` | 开发指南：目录、数据格式、校验、踩坑 |
| `docs/switch-verification-checklist.md` | 真机验收清单（解耦部署版） |
| `docs/HANDOFF.md` | 接手总览与当前状态 |
| `docs/superpowers/specs/` | 各里程碑设计规格（历史决策快照） |
| `docs/superpowers/plans/` | 各里程碑实施计划（历史决策快照） |

---

## 7. 边界

- 不修改 `H:/code/rea/smjre/`（迁移器），那是另一个项目
- 转换器与真实素材不在本仓库；框架只消费符合 v3.1 契约的游戏包
- 不兼容旧结构；旧脚本到契约形状的转换由外部迁移器负责
