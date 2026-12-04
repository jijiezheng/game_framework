# 交接文档：通用 Galgame 框架 v3.1

> 面向：接手本项目的下一个 agent。
> 写于 2026-12-04 12:00。所有"当前状态"均以本日磁盘实测为准，不是设计稿。
> 读完这一份即可接手，不需要回溯历史对话。

---

## 0. 一句话现状

核心逻辑已经稳定（110 个 host 单测通过、Switch 交叉编译通过）；当前瓶颈**不在核心，而在「契约数据 → 表现层消费」这条闭环**——表现层解析器已就绪，但剧本里没有对应的数据，所以画面和声音都没接上。

---

## 1. 已确立的架构共识（最重要的部分）

### 1.1 双向解耦

**框架**与**游戏包**是两个可以独立开发、独立升级、独立发布的产物，它们之间只有一层契约。

- 框架升级：重新编译，所有游戏包直接受益，游戏不用动
- 游戏修改：替换游戏包，框架不用动
- 判定标准：**若一次变更需要同时改框架代码和游戏包，说明契约有漏洞，应先修契约**

### 1.2 契约的三个组成部分

| 部分 | 作用 |
| --- | --- |
| `manifest.json` | 游戏包向框架自我介绍（标题、剧本入口、资源路径、版本要求） |
| `content` 不透明透传 | 核心只序列化 `content_raw`、原样交给表现层，**不解析任何游戏字段** |
| 三 API + 四态结果 | `StepUntilSuspendOrEnd` / `SubmitAdvance` / `SubmitPlayerChoice`；`NeedAdvance` / `NeedChoice` / `Ended` / `Error` |

**`content` 不透明是双向解耦的核心机制**：游戏加新字段（voice / emotion / cg_id）不需改框架；框架换渲染方式也不需改游戏。一旦核心开始解析 `lines` 或 `role`，双方就被焊死。

### 1.3 跨平台分层

平台无关的部分要厚，平台相关的部分要薄：

```
游戏核心 + 表现层（平台无关，SDL2 本身跨平台）
        ↓
IResourceProvider 抽象接口 ← 关键分界线（尚未实现）
        ↓
平台后端（Switch / 桌面 / Web，各几十行）
        ↓
资源包（跨平台通用格式，ZIP 或自定义 PAK）
```

注意：**上一版方案曾把资源访问绑死在 libnx 的 `romfsMountFromFsdev`（Switch 专有 API），已被用户否掉**。正确做法是引入 `IResourceProvider` 抽象，资源包用跨平台格式。

### 1.4 版本纪律

- `format_version` 只能递增，语义只能追加，不能修改或删除既有字段含义
- 框架必须保留旧版本解析路径，不得"就地升级"旧格式
- 遇到不支持的版本必须明确报错，不静默猜测
- 完整契约规范见 `docs/framework-game-contract.md`

---

## 2. 当前实际状态（2026-12-04 实测）

### 2.1 核心层 ✅ 稳定

- `source/core/` 六个模块（M1 状态 / M2 guard / M3 校验 / M4 状态机 / M5 诊断 / M6 管理）+ 图加载器
- C++11，`-fno-exceptions -fno-rtti`，不 include 任何平台头
- **110 个 host 单测，0 失败**（`tests/build/core_tests.exe`）
- 确定性顺序 `(-priority, decl_index)`；`content` 全程不透明透传
- 加载器已改为逐元素切片解析，内存峰值 58.4 MB → 23.6 MB

### 2.2 表现层 ⚠️ 实现就绪、数据为空

- `source/vnview.cpp`：黑底白字 + 翻页 + 选项，最小可玩
- `source/presentation/content.h`：已能解析 v3.1 六个块——`scene` / `audio` / `media` / `dialogue` / `interaction` / `systemFlags`
- `source/presentation/cue.h`：字中（at_char）/ 定时（after_ms）/ 立即（immediate）三种 SE 触发与快进补播策略，有单测
- **但**：`playSe` 仍只打日志、未接 mixer；scene / audio / media / systemFlags 未接；读档/回溯后的 `onAfterRestore` 校准入口还不存在

### 2.3 数据 ⚠️ 最小集

- 入口剧本：`romfs/script/story.v31.graph.json`（路径写死在 `main.cpp:24`），**1.38 MB**
- 694 节点 / 1057 边 / 20 结局（175 presentation / 498 router / 21 terminal）
- **这是契约版**：所有节点的 `content` 只有一个 `dialogue` 块（175 个 presentation 节点都有），没有 scene / audio / media / interaction / systemFlags。`dialogue.text` 把原本一整段台词拼在一起
- 另有一个 `romfs/script/story.graph.json`（7.84 MB）是**原始版**：`content` 里有 `lines` / `title` / `role` / `block` 等旧字段，其中 58 个 presentation 节点无台词。**它不是入口**，但迁移器需要用它做对照
- romfs 里没有任何 BGM / SE 资源；只有 3 张占位图和字体
- 节点粒度问题：契约版把 `PROL_A` 上百句拼进了一个 `dialogue.text`，与此前裁定的"每句台词一个 presentation 节点"冲突——纵向切片必须拆成逐句节点

### 2.4 通关能力

三种选项策略实测：**1/3 能到结局** `NANA_M08`（27 步）。另两种卡在 `D2_G03` / `D2_G00` 的往回走的选项——这类是 Galgame 常见的回溯/多周目设计，不是 bug。旧的 `NO_EXIT_REWIRED` 硬回边已全部消失。

### 2.5 校验器

- 现成可执行文件 `tests/build/graph_check.exe` 可用，实测 **0 error / 237 warning**
- `tools/graph_check/` 源码目录**已不存在**，`tests/CMakeLists.txt` 里也没有 graph_check target
- 警告大头是 `ROUTER_WITHOUT_FALLBACK`（212 条级别）

---

## 3. 外部审查给出的下一步路线

另一个 agent 审查后建议：**不要横向同时铺开 P3/P4/P5，先做一个可验证的纵向切片**。

### 推荐路线 1：纵向切片

选 `_START → LOGO → STITLE → SMAIN → PROL_A` 短段（前二十句），让迁移器输出完整 v3.1 载荷（拆出应显示的台词节点、折叠初始化赋值、补 scene/audio/systemFlags）；框架侧补最小舞台、音频总线与 restore 校准，实机验证。

- 收益：首次打通"数据→核心→表现"全链，暴露真实契约冲突，为后续迁移定样板
- 代价：需要同时动迁移器和框架

路线 2（数据管线优先）适合路线 1 验证通过后的扩面；路线 3（壳层优先：Boot/Title/Gallery/Settings/Replay）可并行但不能替代前两者。

> 外部审查原文提到"40 个 router、20 个 terminal 的 lines 被置空、58 个 presentation 无台词"——这是对**原始版** `story.graph.json` 的观察（实测 58 个空 presentation 属实）。入口的契约版 `story.v31.graph.json` 情况不同：175 个 presentation 都有 `dialogue` 块，只是没有 scene / audio 等演出块。两版对照见 §2.3。

### 两个待用户拍板的取舍

1. **语音是否纳入这一刀**：`smjre` 里有 `cv_ogg/*.OGG`，但 `Mix_LoadWAV` 不读 OGG——要么先转 WAV，要么这一刀不验证语音
2. **逐句拆分是否只作用于这一段样本**：其余剧本暂不动，还是全量重做

### 切片的预期可见效果

标题卡 → 房间背景 → 逐句正文与说话人 → 其中一句打到第 N 个字时响一次 SE → 切后台再回来不会把延迟音效一次性补播。`STITLE` / `SMAIN` 只验证入口链路，不做菜单 UI（那是 P4）。

---

## 4. 边界与禁区（务必遵守）

1. **不要碰 `H:/code/rea/smjre/` 转换器**。用户明确说过：那是另一个项目。虽然纵向切片需要迁移器配合，但动手前必须先得到用户明确许可。
2. **不要改 `romfs/script/` 下的剧本数据**，除非用户明确要求。用户会频繁重新生成剧本（今天已重生成三次：03:02、03:16、03:50、11:15）。
3. **不要改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`**。那是用户拥有的实现期防偏差基准，文档开头写明"要改本文必须先获得确认"。
4. **剧本更新后必须 `make clean && make`**：增量 `make` 检测不到 romfs 内容变化，会继续打包旧剧本（踩过一次，nro 时间戳停在 03:20 而剧本已是 03:50）。

---

## 5. 环境与工具链速查

### 5.1 编译 Switch 版本

唯一正确入口是 `build.bat`，它执行：

```
"F:\devkitPro\usr\bin\bash.exe" -lc "cd /f/ai/game_dev && make"
```

必须用 devkitPro 自己的 MSYS2 登录 shell——devkitPro 的 MSYS2 根在 `F:\devkitPro`，工具链在 `F:\devkitPro\opt\devkitpro`，只有它自己的 shell 里 `/opt/devkitpro` 才是有效挂载点。

**在外部 Git Bash 里直接 make 会踩两个坑**：

1. `devkitA64/base_tools` 用 sed 从 `DEVKITPRO` 推导 `DEVKITPATH`，本机 MSYS2 的 sed 会吃掉转义，输出空串 → `PORTLIBS` 为空、`PATH` 不加编译器 → 报 `SDL2/SDL.h: No such file`。可用 `make DEVKITPATH='/f/devkitPro/opt/devkitpro'` 绕过。
2. make 不把 `TMP` 传给子进程，gcc 退回 `C:\WINDOWS` 建临时文件 → `Permission denied`。且 `TMP=/f/tmp` 这种 POSIX 写法对原生 Windows gcc 无效，必须 `F:/tmp`。

产物：`game_dev.nro`（约 34 MB）、`game_dev.elf`、`game_dev.nacp`。全量编译约 55 秒，零警告。

### 5.2 host 单测（MSVC）

`tests/build/` 是 CMake + Ninja + MSVC 构建目录。跑法：`cd tests/build && ./core_tests.exe`。

CMake 报 `RC Pass 1 ... no such file` 时，显式指定 rc.exe / mt.exe 路径，或从 "x64 Native Tools Command Prompt" 里跑。

### 5.3 实机验证

本机**没有 Switch 模拟器**。验证方式：拷 `sd:/switch/game_dev.nro`，插回 Switch，**按住 R 点开一个已安装游戏**进 hbmenu（application 模式，内存够）；不要从相册图标进（applet 模式，内存不够会黑屏弹回）。

按键：`A` 翻页/推进/确认，`B` 跳末页，`↑↓` 选项，`+` 退出。

### 5.4 性能数据

以下是对**原始版剧本**（`story.graph.json`，8.28 MB）实测的，契约版只有 1.38 MB，实际占用应显著更低，尚未重新测量：

- 加载峰值 **23.6 MB**，常驻 15.5 MB，`content_raw` 5.1 MB
- PC 加载 0.50 s，Switch 预计 2–3 s（同步加载，会黑屏）
- 字体 15.7 MB 是 nro 体积主要来源，子集化收益最大（当前 nro 约 34 MB，其中 romfs 24 MB）

接线手时如需准确数字，用 `/f/tmp/mem2.cpp` 探针（MSVC 编译，`GetProcessMemoryInfo` 分阶段打点）对入口剧本重测。

---

## 6. 文档索引

| 文档 | 用途 |
| --- | --- |
| `docs/HANDOFF.md` | 本文件，交接总览 |
| `docs/framework-game-contract.md` | 框架—游戏契约：manifest schema、content 透传、版本兼容矩阵、双方验收标准 |
| `docs/galgame-authoring-guide.md` | 开发指南：目录、数据格式、校验、踩坑清单、编译步骤（已与当前代码对齐） |
| `docs/superpowers/specs/2026-12-03-galgame-framework-design.md` | 六模块内部设计规格，用户拥有，改前需确认 |

---

## 7. 接手后的第一个动作建议

1. 跑 `./tests/build/core_tests.exe` 确认 110 个测试仍全过（10 秒）
2. 跑 `./tests/build/graph_check.exe romfs/script/story.v31.graph.json` 看当前剧本状态
3. **先问用户**两个待决取舍（语音是否纳入、逐句拆分范围）和是否允许碰迁移器
4. 得到许可后再按 §3 的纵向切片路线写设计文档到 `docs/superpowers/specs/`，经用户确认后才进入实施与 TDD
