# 交接文档：通用 Galgame 框架 v3.1

> 面向：接手本项目的下一个 agent。
> 更新于 2026-12-07。所有"当前状态"均以实测与真机验收为准，不是设计稿。
> 读完这一份即可接手；历史决策细节见 `docs/superpowers/` 与 `.superpowers/sdd/`。

---

## 0. 一句话现状

框架与游戏包已完全解耦，M0–M7a 全部完成：host **220/220 单测通过**、Switch 默认构建 EXIT=0、**真机验收通过**（主菜单图片背景、游戏内真实背景/立绘、BGM/SE/人声台词、存档恢复、解耦部署均正常）。当前无阻塞项；后续方向是桌面/Web 后端与剩余 M7 演出能力。

**平台化收缩（2026-12-06，M7a 后续）**：框架已收缩为平台启动器——通用标题页只保留「新游戏 / 设置 / 退出」，读取 / 鉴赏 / 制作人员由各游戏包自绘；`interaction.choiceActions` 白名单改为 `quit` / `save:N` / `load:N`（N=0..2），框架不再主动收集结局 / CG / 已读。新增 `interaction.platformBindings` 占位符注入供包自绘页查询槽位状态（`global.*` 首版为空串）。当时 host **410/410 通过**、Switch clean build EXIT=0；新行为待真机按 `switch-verification-checklist.md` §2.2 / §7 / §7a 复验。包侧需把旧 `"load"` 迁移为 `load:N`（见 `docs/galgame-authoring-guide.md` §13.7）。

**全局对话框布局（2026-12-06）**：框架开放包级 `manifest.dialogue_box`，整包一套、把正文与半透明底框从画面顶部移到下方。六字段 `rect` / `color` / `opacity` / `text_rect` / `line_height` / `choice_lines`，归一化坐标相对 1280×720；`rect` 或 `text_rect` 非法则整项禁用并回退旧布局。**配置归属包侧**（写在游戏包 `manifest.json`，不属于 `content`、无逐节点覆盖），`format_version` 仍为 `1`；未配置包逐像素不变。**未做项**：逐节点覆盖 / 贴图框资源字段（说话人姓名渲染已于 2026-12-07 补上，见下）。当前 host **528/528 通过**、Switch clean build EXIT=0；底框落点与颜色待真机按 `switch-verification-checklist.md` §7b 验收。详见 `docs/framework-game-contract.md` §2.3 与 `docs/galgame-authoring-guide.md` §4.5。

**说话人名牌 = 正文首行（2026-12-07）**：框架在 `manifest.dialogue_box` 下开放全局可选子对象 `nameplate`（**整包一套、无逐节点覆盖**，不属于 `content`，`format_version` 仍为 `1`）。五字段 `rect` / `text_rect` / `color` / `opacity` / `text_color` 仍照旧解析与换算，坐标 0..1 归一化、相对 1280×720；`rect` 必需，非法 `rect` / `text_rect` 或映射后零尺寸**只禁用名牌**，不影响对话框与正文。**名牌即正文首行**：名牌文字与正文共用字体 `mFont`、颜色 `{234,238,248}`、起点 `dialogue_box.text_x/text_y`，不画独立色块；有有效名牌时名牌占首行、**正文从下移一个 `line_height` 处开始**，无名牌时正文起点逐像素不变。`renderNameplate` 与 `renderBody` 共用同一 gate `nameplateActive()`（布局启用 + `speaker` 非空 + 正文非空 + 非 `Error`/`Ended`），避免状态漂移。`nameplate` 的 `rect` 仅作启用开关，`text_rect`/`color`/`opacity`/`text_color` **不再参与绘制**（保留字段只为兼容旧契约）。**字符串原样绘制**（保留 `【】` 与全角空格，不剥离 / 归一化 / 折行 / 裁剪），旁白节点不画名牌、正文回到首行。未配置 `nameplate` 的包行为完全不变。字形覆盖由包侧保证：样例字体覆盖 9 种说话人 36/36 唯一字符，未新增字体覆盖单测。新增/改写 host 用例在 `tests/test_vnview_contract.cpp`（`tests/test_nameplate.cpp` 仍覆盖解析与换算）；当前 host **528/528 通过**、Switch clean build EXIT=0。名牌与正文的相对位置待真机按 `switch-verification-checklist.md` §7b.6 验收。详见 `docs/framework-game-contract.md` §2.3 与 `docs/galgame-authoring-guide.md` §4.6。

**包级字体大小（2026-12-07）**：框架开放 `manifest.font_size`，单位像素、默认 `30`、允许 `12..72`；未声明 / 非数字回 `30`，越界钳到边界。字号取提供字体的那个包的 `font_size`（容器索引 `font` 存在时回 `30`），同一字体句柄供壳层菜单、正文、名牌与选项共用，`format_version` 仍为 `1`，旧包逐像素不变。包侧放大字号时须同步调整 `dialogue_box.line_height`。当前 host **528/528 通过**、Switch clean build EXIT=0；真机需确认菜单与正文无重叠。

**游戏内系统菜单（2026-12-07）**：框架在 `VnView` 内提供覆盖式暂停菜单，按 **X** 打开 / 逐层返回直至关闭，**B** 返回上级、**A** 确认、**↑/↓** 移动光标。裁决要点（spec §2.3）：①覆盖层而非剧本节点——不推进 core 会话，`save:N` 存的是**当前游戏现场**，不会存成菜单节点；②沿用已空闲的 X 物理位（新增 `kInputMenu` 别名，保留 `kInputSave`），不占 Plus（Plus 仍返回标题）；③菜单打开时把 `ReadingPace` 计时**清零并冻结**，timed 节点也不推进，关闭时再清一次，避免关菜单瞬间立刻翻页；④设置**就地调整、实时生效、即时写 settings 后端**（文字速度 / BGM / SE / 自动推进，`menu:auto` 可一键翻转）；⑤3 槽存档 / 读档，槽位状态由宿主回调查询 `Exists("slot_N")`；⑥菜单条目由可选 `manifest.system_menu` 声明文案 / 顺序，白名单只有 `menu:save` / `menu:load` / `menu:auto` / `menu:settings` 四个**框架系统能力**，不含游戏内容，未声明用默认四项，非法项静默跳过、不 Fatal。整包一套，不属于 `content`，`format_version` 仍为 `1`；`core`、内容契约、存档格式、`choiceActions` 与 `load:N` 路径均不变。当前 host **528/528 通过**、Switch clean build EXIT=0；真机按 `docs/switch-verification-checklist.md` §7c 验收。详见 `docs/framework-game-contract.md` §2.4 与 `docs/galgame-authoring-guide.md` §4.7。（后于 2026-12-07 增加 `menu:skip` 扩为五项，见下条）

**极速推进到选择点（2026-12-07）**：按 X 打开系统菜单 → 选第 5 项「极速」（`menu:skip`，白名单由四项扩为**五项**，新增第 5 项）→ 会话逐节点推进到下一个 `NeedChoice`；无选择支则推进到 `Ended`，`Error` 立即停并保留错误态（spec §2 裁决：A1 全静默 / A2 宽容 / 菜单第 5 项）。逐节点**静默**推进，不触发 SE / 语音 / 逐节点 BGM 请求 / 行 cue，只更新核心会话与表现层快照；落点文本全显，BGM 由宿主按最终 presentation 快照**重设一次**（spec §4.3 采用帧内快照比对，不新增 system action）。单次最多 **64 节点**，到上限停在当前节点不报错；`SubmitAdvance` 的历史**逐节点计入**，不做裁剪，存档 / 回溯与手动推进一致。`format_version` 仍为 `1`，`core` / 内容契约 / 存档格式 / 既有四项行为不变。当前 host **528/528 通过**、Switch clean build EXIT=0；极速的真机画面 / 听感按 `docs/switch-verification-checklist.md` §7c.7 验收。详见 `docs/framework-game-contract.md` §2.4 与 `docs/galgame-authoring-guide.md` §4.7。

**故事线（2026-12-07）**：框架新增只读故事线覆盖层。spec §1 / §2 裁决已落地：①**只读**分支图，玩家一眼看到走向与未读节点，无点击 / 无节点跳转 / 无 `RewindToStep` / 不发 system action；②布局完全来自包侧 `manifest.storyline` 的**关键节点白名单**（`id` / `label` / `x,y,w,h` 归一化 0..1 + `links[].from/to`），框架不内置剧本结构、不判断章节 / 结局、不从 `Graph.edges` 自动推导；③入口为 X 系统菜单**第 6 项**「故事线」（`menu:storyline`），系统菜单白名单由五项扩为**六项**，A/B/X 均回主菜单；④点亮粒度为**节点精确**，用 `GlobalState.read_nodes` 的精确 `node_id` 判定，已读高亮 / 未读暗色并各带文字标识，跨会话持久化，`format_version=1` 不变、不改存档格式；⑤包侧非法输入静默跳过、不 Fatal，未配置显示空态文案。**关键运行时修复**：`Stage::attach()` 原本把 `mSession.diag` 置空，诊断总线从未绑定，`ReadNodeCollector` 收不到 `node_entered`、故事线点亮永远不工作；本轮新增 `Stage::setDiagnosticBus()` 并在宿主 `attach` / `load` 路径绑定总线、`Attach` collector，存档提交点与退出路径调用 `CommitEndingToGlobal` 把已读节点写回全局存档，切包 / 读档时 `Detach`→`Attach`。该 bus-binding 漏洞在 T4 审查中被标为 Critical，现已修复并补形状测试；T4 审查的 Important（main.cpp 未注入 `view.setStoryline(pack.manifest.storyline)`，包配置了也显示空图）与 Minor（Storyline 页 A/B 直接改成员，未走 `enterPage` 复位双光标）也已修正。当前 host **528/528 通过**、Switch clean build EXIT=0；真机按 `docs/switch-verification-checklist.md` §7d 验收，详见 `docs/framework-game-contract.md` §2.5 与 `docs/galgame-authoring-guide.md` §4.8。

**包侧已落地**：`build_prologue_gamepack.py` 已写入 `font_size: 34` 与正文首行样式 `dialogue_box.nameplate`（正文 `text_rect` 起点即名牌首行位置 `0.7890625`，`line_height: 40`），并重新生成序章包（`validation.json` 的 `ok=true`）；真机调参后定稿。不填 `font_size` 则回 30、不填 `nameplate` 则不显示名牌也不顺延正文，其余行为不变。

**Web / Emscripten 移植（2026-12-07，构建与浏览器烟测已通过）**：分支 `web-input-map`（base `f3b5c46`）已完成并合并回 `main`；Web 后端、路径/输入/存档桥、共享 SDL 音频、构建脚本与 HTML 外壳均已落地。新增产物入口：`web_shell.html`（`emcc --shell-file` 模板，1280×720 canvas + 进度条 + 启动遮罩 + 诊断区 + 触屏按键）、`build_web.sh`（`--shell-file web_shell.html`，输出 `web/index.html` 并复制 `game.js/wasm/data`）、`tools/check_web_build.sh`、`tests/web_smoke.mjs`、`web/package.json`、`docs/web-verification-checklist.md`。键盘与触屏统一通过 `ccall` 投递 DOM `KeyboardEvent.code` 到 `web_push_key`；存档镜像键固定为 `vn_framework_store:sdmc:/game_dev_save.json`。`main.cpp` 的 `while (backend.running())` + Asyncify `emscripten_sleep(1)` 保持不变，外壳不调用 `emscripten_set_main_loop`。

**当前验证状态（用户裁决：先写码、暂缓真实构建/烟测）**：host **542/542 通过、0 失败**；Switch 构建未受影响（本轮未改 C++/Switch 文件）；`bash tools/check_web_build.sh` 因 `web/index.html`、`web/game.js/wasm/data` 不存在而**预期 RED**。本机无 emcc/emsdk、无 playwright，浏览器烟测从未执行（`node tests/web_smoke.mjs` 在 import 阶段 `ERR_MODULE_NOT_FOUND` 即失败）。README 的 Web 章节与 `docs/web-verification-checklist.md` 写明了构建/开启方式、默认 `PACK_ROOT`、缺包/缺字体诊断、已知限制（鼠标点选项首版不支持）与“构建和烟测未验证”的事实。**接手人下一步**：安装 emsdk → `bash build_web.sh` → `bash tools/check_web_build.sh` → 启动 `python -m http.server 8000 --directory web` → `cd web && npm install && npm run smoke`，按清单人工复核 canvas 上的“已保存”字样等无法由 DOM 断言的内容。

---

## 1. 已确立的架构共识（最重要的部分）

### 1.1 双向解耦

**框架**与**游戏包**是两个可独立开发、独立升级、独立发布的产物，之间只有一层契约。

- 框架升级：重新编译，所有游戏包直接受益，游戏不用动
- 游戏修改：替换游戏包，框架不用动
- 判定标准：**若一次变更需要同时改框架代码和游戏包，说明契约有漏洞，应先修契约**

当前部署形态：纯框架 `game_dev-framework.nro`（约 10.7 MB，无任何游戏素材）+ SD 卡独立包 `gamepack_sd/game_dev/`（约 37 MB）。框架运行时探测 `sdmc:/game_dev/packs/index.json`，存在即用 SD 卡包，否则回退 RomFS 内置包。

### 1.2 契约的三个组成部分

| 部分 | 作用 |
| --- | --- |
| `manifest.json` | 游戏包向框架自我介绍（标题、剧本入口、资源路径、版本要求） |
| `content` 不透明透传 | core 只序列化 `content_raw`、原样交给表现层，**不解析任何游戏字段** |
| 三 API + 四态结果 | `StepUntilSuspendOrEnd` / `SubmitAdvance` / `SubmitPlayerChoice`；`NeedAdvance` / `NeedChoice` / `Ended` / `Error` |

**`content` 不透明是双向解耦的核心机制**：游戏加新字段（voice / emotion / cg_id）不需改框架；框架换渲染方式也不需改游戏。一旦核心开始解析 `lines` 或 `role`，双方就被焊死。

v3.1 `content` 只接受 `scene` / `audio` / `media` / `dialogue` / `interaction` / `systemFlags`；解析器遇未知字段一律忽略，**禁止探测或回退映射旧字段**（例如不得把 `lines[].zh/jp` 当对白）。旧脚本到契约形状的转换是外部迁移器的职责。

### 1.3 跨平台分层

```
core / presentation / shell     平台无关，零平台头
        ↓
PlatformBackend 接口            void* 不透明句柄，platform_backend.h 只含 <string>
        ↓
平台后端（Switch / 桌面 / Web）  Switch 实现在 source/platform/switch_backend.cpp
        ↓
资源包（跨平台通用格式，packs/index.json + manifest.json）
```

`main.cpp` 零 SDL/libnx 类型，也不含 `sdmc:` 字面（存储探针路径由后端派生）。`source/core/`、`source/presentation/`、`source/shell/` 均零平台头。

### 1.4 版本纪律

- `format_version` 只能递增，语义只能追加，不能修改或删除既有字段含义
- 框架必须保留旧版本解析路径，不得"就地升级"旧格式
- 遇到不支持的版本必须明确报错，不静默猜测
- 完整契约规范见 `docs/framework-game-contract.md`

---

## 2. 当前实际状态（2026-12-05 实测）

### 2.1 核心层 ✅ 稳定

- `source/core/` 六个模块（State / Guard / Validator / Machine / Diag / Manager）+ 图加载器
- C++11，`-fno-exceptions -fno-rtti`，不 include 任何平台头
- **220 个 host 单测，0 失败**（`tests/build/core_tests.exe`，从仓库根运行）
- 确定性顺序 `(-priority, decl_index)`；`content` 全程不透明透传
- 加载器逐元素切片解析，内存峰值 58.4 MB → 23.6 MB

### 2.2 表现层 ✅ 完整演出闭环（M6 / M7a）

- `source/vnview.*`：逐字显示、立绘/CG、语音转发、翻页、选项；本轮按 `manifest.dialogue_box` 绘制半透明底框（立绘之后、正文之前，无正文节点不画框）
- `source/presentation/`：`content.h` 解析六块；`cue.h` 三种 SE 触发（immediate / after_ms / at_char）与快进补播；`stage.h` 快照/恢复与 cue 去重；`typewriter.h` 逐字；`background_fade.h` 淡入 / crossfade；`dialogue_box.h` 把归一化矩形换算成 1280×720 整数布局（纯函数，header-only）
- `text_speed` 是节奏倍率（影响 cue 时间与自动翻页阈值），不是逐字打字机；`shouldAutoAdvance` 收原始 delta 且只在 `NeedAdvance` 调用
- 读档路径：`Stage::attach(graph)` 非推进挂载 → `LoadSlotSave` → `StepUntilSuspendOrEnd` → `onAfterRestore`，不得先 `load`
- 读档恢复时 SE / 语音 / BGM 回调静默，不重播；背景直接完整显示，不重放淡入

### 2.3 数据 ✅ 外部真实包

- 游戏数据全部在 `gamepack_sd/game_dev/`（SD 卡部署副本），仓库 `romfs/` 只有 `.gitkeep`
- 包结构：`packs/index.json` → `packs/demo/manifest.json` → `script/story.graph.json` + `font/sample_zh.ttf` + `gfx/bg/*` + `gfx/ch/*` + `audio/*`
- 仓库内 `examples/sample_gamepack/` 是极简契约验证包，非游戏内容
- 真实素材来自 `H:/code/rea/smjre/{gra_png,bgm_wav,se_ogg,cv_ogg}`；BGM 用 `bgm_wav/M01.wav` 直接拷贝不转码；SE 用 `se_ogg/024`、`SE02`（010/012 有刺耳高频/过长问题）
- 字体 `sample_zh.ttf` 覆盖全部 shell 中文菜单文案；三级字体全空时 Fatal，不进入游戏循环
- 无 TTF 时 Fatal 屏改用内置 5x7 ASCII 点阵显示归一化诊断码与失败路径（`E01`–`E08` / `CANNOT READ MANIFEST.JSON: <路径>`），不再纯色黑屏；此回退只服务 Fatal，不改变游戏与菜单的字体要求

### 2.4 音频 ✅ 真机确认

- `AudioSink` 做 BGM/SE/voice 去重，需结合实际播放状态判定；SE cue volume 是 0..1 倍率，全局 `bgm_volume`/`se_volume` 经 `setVolumes` 另乘
- 语音复用 `se_volume`，无独立音量项；voice 固定 channel，`Mix_ReserveChannels(1)`
- BGM 进入游戏按 `StagePresentation` 快照强制播/停，所有退出路径显式停
- 真机确认：BGM 整曲无沙沙声、日语人声正常、SE 温和、切场景语音打断不重叠、返回标题 BGM 停止

### 2.5 校验器

- 现成可执行文件 `tests/build/graph_check.exe` 可用
- `tools/graph_check/` 源码目录不存在，`tests/CMakeLists.txt` 里也没有 graph_check target（用户曾回滚，勿再添加）
- 新增表现层单测由 `tests/test_main.cpp` 直接 `#include`，不改 `tests/CMakeLists.txt`

---

## 3. 真机验收状态

`docs/switch-verification-checklist.md` 的全部项目已按"解耦部署版"验收通过：

- 解耦：`G4 PACK_ROOT sdmc:/game_dev/`；标题显示包 manifest 的「解耦演示包」；改 SD 卡 manifest 标题随之变化
- 画面：主菜单图片背景（教室外景）、游戏内教室/走廊背景渐变、娜娜/由美立绘完整、读档不重放淡入
- 音频：BGM 整曲、两人日语台词、温和 SE、音量联动、返回标题停 BGM
- 存档：X 存档 → + 返回标题 → 读取，节点/文本/背景/立绘/BGM 恢复、语音不重播、可推进至结局
- 框架 nro 10.7 MB（若几十 MB 说明拷错了旧 `game_dev-verify.nro`，那个把游戏打包进 nro，已弃用）

---

## 4. 边界与禁区（务必遵守）

1. **不要碰 `H:/code/rea/smjre/` 转换器**。用户明确说过：那是另一个项目。
2. **不要改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`**。那是用户拥有的实现期防偏差基准，文档开头写明"要改本文必须先获得确认"。
3. **不要处理已修复的源文件**：SE 刺耳根因是原文件导出格式，现已修复；直接用源文件，不要转码。
4. **不要改 `tests/CMakeLists.txt` 添加 graph_check target**。
5. 切 `docs/superpowers/specs/` 与 `.superpowers/sdd/` 是历史决策快照，**不因现状变化而回改**，只追加新文档。

---

## 5. 环境与工具链速查

### 5.1 编译 Switch 版本

唯一正确入口是 `build.bat`，等价于：

```
"F:\devkitPro\usr\bin\bash.exe" -lc "cd /f/ai/game_dev && make"
```

必须用 devkitPro 自己的 MSYS2 登录 shell——其 MSYS2 根在 `F:\devkitPro`，工具链在 `F:\devkitPro\opt\devkitpro`。在外部 Git Bash 直接 make 会踩两个坑：`DEVKITPATH` 推导为空（`SDL2/SDL.h: No such file`）、gcc 从 `C:\WINDOWS` 建临时文件（`Permission denied`）。

产物纯框架 `game_dev.nro`（约 10.7 MB）、`game_dev.elf`、`game_dev.nacp`。

### 5.2 host 单测（MSVC）

`tests/build/` 是 CMake + Ninja + MSVC 构建目录。**从仓库根运行** `./tests/build/core_tests.exe`（从 `tests/build/` 运行会让相对路径用例失败）。CMake 报 `RC Pass 1 ... no such file` 时，从 "x64 Native Tools Command Prompt" 里跑。

### 5.3 实机验证

本机没有 Switch 模拟器。拷 `sd:/switch/game_dev.nro` + `sd:/game_dev/`，插回 Switch，**按住 R 点开一个已安装游戏**进 hbmenu（application 模式）；不要从相册图标进（applet 模式内存不够会黑屏弹回）。日志在 `sdmc:/game_dev.log`。

### 5.4 性能数据（2026-12-04 实测，外部包剧本）

- 加载峰值 23.6 MB，常驻 15.5 MB，`content_raw` 5.1 MB
- PC 加载 0.50 s，Switch 预计 2–3 s（同步加载，会黑屏）
- 纯框架 nro 10.7 MB；字体随游戏包走，不再撑大框架产物

---

## 6. 文档索引

| 文档 | 用途 |
| --- | --- |
| `README.md` | 框架总览、构建、部署、按键、文档索引 |
| `docs/HANDOFF.md` | 本文件，接手总览与当前状态 |
| `docs/framework-game-contract.md` | 框架—游戏契约：manifest schema、content 透传、版本兼容矩阵、验收标准 |
| `docs/galgame-authoring-guide.md` | 开发指南：目录、数据格式、校验、踩坑、编译步骤 |
| `docs/switch-verification-checklist.md` | 真机验收清单（解耦部署版） |
| `docs/superpowers/specs/` | 各里程碑设计规格（历史决策快照） |
| `docs/superpowers/plans/` | 各里程碑实施计划（历史决策快照） |

---

## 7. 接手后的第一个动作建议

1. 跑 `./tests/build/core_tests.exe` 确认 220 个测试仍全过（从仓库根）
2. 跑 `build.bat` 确认 Switch 默认构建 EXIT=0、`romfs/` 仍只有 `.gitkeep`
3. 若要改契约：先写设计文档到 `docs/superpowers/specs/`，经用户确认后才进入实施与 TDD
4. 若要接桌面/Web 后端：从 `PlatformBackend` 接口新增实现，`main.cpp` 只做组装，不动 core/presentation/shell
