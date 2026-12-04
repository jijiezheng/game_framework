# M5 平台后端设计（Switch 优先）

日期：2026-12-04
状态：设计起草，待批准
前置：M0–M4 已并入 `main`（manifest 契约、`IResourceProvider`、平台无关 Stage/演出快照、Shell 双循环）。

## 1. 意图与 why

原路线图把 M5 定义为「Switch / 桌面 / Web 后端各实现 provider、渲染、输入与真实音频输出，
切换后端不改框架；fixture 在实机出声」。截至 M4，框架已经做到核心 / presentation / shell
零平台头，但**启动、输入、音频、存储路径、资源根仍硬编码在 `source/main.cpp` 里**
（`switch.h`、`hid*`、`appletMainLoop`、`romfs:`、`sdmc:`），BGM / SE 回调只打日志，
M4 落盘的四项设置没有任何消费者。

M5 要补齐的是「框架能换平台」这件事的**第一块真后端**：把 Switch 特有调用收进一个
后端实现，让 Stage 的音频回调真正出声，让设置真正生效。桌面与 Web 后端不在本里程碑
实现，但本里程碑抽出的接口必须为它们留好位置——否则 M6 又要返工。

## 2. 目标 / 非目标 / 反目标

### 目标

1. **平台边界抽象**：新增平台后端接口，Switch 实现它；`main.cpp` 只依赖接口与语义输入，
   不再直接 include `switch.h`、不再直接调 `hid*` / `appletMainLoop`。
2. **真实音频**：BGM / SE / 语音经 SDL_mixer 从游戏包资源出声；恢复存档后 BGM 按快照继续。
3. **设置消费**：`bgm_volume` / `se_volume` 接 mixer 音量；`text_speed` 与 `auto_advance`
   控制文本推进节奏与自动翻页。
4. **可测性**：把推进节奏做成平台无关纯逻辑，host 单测锁定；Switch 构建三连验证编译与打包。

### 非目标

- 不实现桌面 / Web 后端，不安装 Emscripten 或桌面 SDL2 开发库。
- 不改核心六模块、不改 manifest / 存档契约、不改 `Stage` 的 cue 与恢复语义。
- 不做逐字打字机渲染、角色立绘绘制、video 渲染、背景淡入 transition。

### 反目标（做了反而算失败）

- 把 SDL 类型或 libnx 头重新引入 `source/core/`、`source/presentation/`、`source/shell/`。
- 为单一 Switch 后端写「通用」框架层抽象，导致接口只有空实现与模板方法。
- 让无字体 / 无音频初始化失败静默降级到黑屏或无字画面——沿用 M4 的 Fatal 规则。

## 3. 约束（继承既有工程约定）

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` / bool + 输出参数，不用异常。
- `source/core/`、`source/presentation/`、`source/shell/` 零平台头；
  `source/platform/`、`source/vnview.*`、`source/shellview.*` 是薄适配层。
- 容器用 `std::map` / `std::set` 保证确定性。
- host 新增单测由 `tests/test_main.cpp` 直接 `#include`，不新增 CMake target；
  现有 178/178 用例保持全绿。
- Switch 构建唯一可靠入口等价于
  `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"`。
- manifest `format_version` 保持 1；游戏包数据不在本仓库。

## 4. 方案与取舍（已定案）

以下四项在起草前已由用户按 A 拍板：

### 4.1 M5 范围 — A：只做 Switch，桌面 / Web 留 M6

- **A（采用）**：本里程碑只交付 Switch 后端的真实音频 + 设置消费 + 平台边界抽离；
  桌面 / Web 明确留给 M6。本机可完整验证，范围可控。
- B：三平台全做。需先安装桌面 SDL2 与 Emscripten，Web 端还要新设计资源加载
  （无本地目录概念），本里程碑无法闭环验收。
- C：抽三平台接口但写桌面 / Web 骨架（音频静音）。能编译但功能不完整，
  与「fixture 实机出声」的验收目标不一致。

### 4.2 平台抽象形态 — A：统一后端接口，Switch 实现，main 只依赖接口

- **A（采用）**：新增 `source/platform/platform_backend.h`（接口）与
  `source/platform/switch_backend.h/.cpp`（Switch 实现）。接口覆盖窗口 / 渲染 /
  输入 / 音频 / 存储路径 / 资源根 / 日志 / 主循环 / 时间源。`main.cpp` 通过接口取能力。
  切换后端时只换实现，框架核心、表现层、Shell 不改。
- B：保持 `main.cpp` 为 Switch 专用入口，桌面 / Web 各复制一份。改动小，
  但明确违反「切换后端不改框架」，M6 必然重写。
- C：只抽输入 / 音频回调，渲染仍直接写 SDL。接口不完整，M6 仍要改 main。

### 4.3 设置消费 — A：音量 + 节奏 + 自动翻页全接

- **A（采用）**：`bgm_volume` / `se_volume` 接 mixer 音量；`text_speed` 控制文本推进节奏；
  `auto_advance` 控制页末自动翻页。四项设置从「落盘无消费者」变成真正生效。
- B：只接音量。节奏与自动翻页留到表现层增强一并做；但设置页已向玩家展示这两项，
  无消费者是可见的功能缺失，不宜再拖。

### 4.4 表现层遗留项 — A：不进 M5

- **A（采用）**：逐字打字机、角色立绘、video、淡入 transition 保持现状不实现，
  作者指南注明归后续表现层增强；`text_speed` 在本里程碑解释为「文本推进节奏」
  （影响 `after_ms` cue 的时间倍率与 `auto_advance` 停留时长），**不是逐字符显现**。
- B：一并做逐字与淡入。M5 升级为表现层 + 平台后端联合里程碑，范围约翻倍，
  且与本里程碑的 Switch 后端主线混在一起不易验收。

## 5. 详细设计

### 5.1 平台后端接口（`source/platform/platform_backend.h`）

接口本身**既不 include SDL 头，也不 include switch.h**，以保证 host 侧可读可编译；
返回给 SDL 适配层的句柄用 `void *` 不透明类型，由 Switch 实现内部转换为真实 SDL 类型，
再由 `VnView` / `ShellViewRenderer` 的构造入参接收并 `static_cast`（这两个适配层本就依赖 SDL）。
`main.cpp` 因此不再 include 任何 SDL / libnx 头，只依赖本接口。

```cpp
namespace platform {

enum InputBit {
    kInputNone    = 0,
    kInputConfirm = 1 << 0,  // Switch A
    kInputCancel  = 1 << 1,  // Switch B
    kInputUp      = 1 << 2,
    kInputDown    = 1 << 3,
    kInputLeft    = 1 << 4,
    kInputRight   = 1 << 5,
    kInputPlus    = 1 << 6,
};
typedef unsigned InputMask;

// 音频回调宿主：路径由调用方（main 的 asset 解析）给出，不含 assetId
class AudioSink {
public:
    virtual ~AudioSink() {}
    virtual void playBgm(const std::string &path, bool play, int fade_ms, bool loop) = 0;
    virtual void playSe(const std::string &path, double volume) = 0;
    virtual void setVolumes(int bgm_0_100, int se_0_100) = 0;
    // 当前正在播放或刚请求播放的 BGM 资源路径；空串表示无。用于播放去重与跨局清场
    virtual const std::string &activeBgmPath() const = 0;
};

class PlatformBackend {
public:
    virtual ~PlatformBackend() {}

    virtual bool init() = 0;                 // SDL video/audio、romfs、hid、TTF_Init
    virtual void shutdown() = 0;
    virtual bool running() = 0;              // appletMainLoop
    virtual InputMask pollInput() = 0;       // 每帧一次，返回本帧按下位掩码
    virtual unsigned nowMs() = 0;
    virtual void present() = 0;              // SDL_RenderPresent

    virtual void *rendererHandle() = 0;      // SDL_Renderer*
    // 字体在 main 选定路径后调用（字体路径依赖包索引解析，不能在无参 init 里加载）。
    // 返回的句柄由后端持有并在 shutdown 统一释放；加载失败返回 nullptr。
    virtual void *loadFont(const std::string &path, int pt_size) = 0;

    virtual AudioSink *audio() = 0;          // 音频不可用时返回 nullptr
    virtual bool readFile(const std::string &path, std::string &out) = 0;
    virtual const std::string &saveFilePath() = 0;
    virtual const std::string &logPath() = 0;
    virtual void log(const char *message) = 0;
};

} // namespace platform
```

- `readFile` 走 `FilesystemResourceProvider` 的同一套 stdio 语义，Switch 实现里由 romfs 挂载保证
  `romfs:` 前缀可读；`pack index` 与 manifest 加载继续复用既有 `IResourceProvider`，
  不重复实现一套 IO。
- 字体路径的选择（`ChooseShellFont`）完全留在 `main`；`backend.loadFont(path, size)` 只负责
  按给定路径加载并持有句柄。返回 `nullptr` 表示加载失败或回退链全空：`main` 按 M4 规则在
  尝试进入游戏前 Fatal，Shell / Fatal 画面只画纯色并写日志。字体句柄由后端在 `shutdown`
  统一释放，`main` 不得自行 `TTF_CloseFont`。
- `AudioSink` 的 `playBgm` / `playSe` 接受**已解析的完整资源路径**；assetId → 路径的
  解析仍由 `main` 现有的 `resolveAssetPath` 负责，平台后端不认识游戏契约。

### 5.2 Switch 实现（`source/platform/switch_backend.*`）

- `init()` 顺序：SDL video → `romfsInit` → `TTF_Init` → SDL audio → `Mix_OpenAudio(44100,
  MIX_DEFAULT_FORMAT, 2, 2048)` + `Mix_AllocateChannels(8)` → `hidInitialize` +
  `hidSetSupportedNpadStyleSet(0x1FF)` → `padInitializeDefault`。字体不在 `init` 加载，
  由 `main` 解析出路径后调 `loadFont`。音频初始化失败不致命（`audio()` 返回 nullptr，
  游戏静音继续）；romfs / video 失败按 M4 规则 Fatal。
- `pollInput()`：每帧 `padUpdate` + `padGetButtonsDown`，映射
  A→Confirm、B→Cancel、方向键→Up/Down/Left/Right、Plus→Plus。
- `running()`：`appletMainLoop()`。
- `nowMs()`：`SDL_GetTicks()`。
- `AudioSink` 实现：`Mix_LoadMUS` + `Mix_PlayMusic`（BGM，fade-in/out 用 `Mix_FadeInMusic` /
  `Mix_FadeOutMusic`），`Mix_LoadWAV` + `Mix_PlayChannel`（SE，映射 volume 0..100 →
  SDL 0..128），`setVolumes` 用 `Mix_VolumeMusic` 与 `Mix_Volume(-1, ...)`。
- 资源缓存：`Mix_Music*` / `Mix_Chunk*` 按路径缓存在 `std::map`，切换 BGM 时先停旧的；
  后端析构时统一 `Mix_FreeMusic` / `Mix_FreeChunk`。
- 日志：`logStep` 现有逻辑平移过来，路径从 `logPath()` 给出（Switch 为 `sdmc:/game_dev.log`）。
- 本文件是唯一允许 include `<switch.h>` 的运行时实现文件；`assets.h/.cpp` 若仍含
  `romfsInit` 等调用，须把这些调用收进本实现，`assets.*` 退化为纯 SDL 纹理 / 字体 /
  音频工具，避免两处初始化。

### 5.3 输入解耦（`source/vnview.*`）

- `VnView::update` 的入参由 `const PadState *pad` 改为 `platform::InputMask down`（平台无关），
  `vnview.h/.cpp` 去掉 `<switch.h>` 直接依赖。
- 映射保持现状语义：终态 Confirm→Dismiss；Cancel 在本里程碑等同 SkipToEnd（B 跳末页）；
  NeedChoice 时 Up/Down/Confirm；NeedAdvance 时 Confirm 翻页；Plus 由 `main` 全局处理
  （游戏中提交进度返回标题，其余界面退出）。
- `main` 不再调用 `padUpdate` / `padGetButtonsDown`，改为每帧 `backend.pollInput()` 并把掩码
  分发给 Shell 与 VnView。

### 5.4 真实音频接线

- `VnView` 构造增加可选注入：`PlaySeFn` / `PlayBgmFn` + 各自 context；默认仍是日志回调
  （保持 host 侧行为不变）。`main` 注入的回调内部用当前包的 `resolveAssetPath` 把 assetId
  解析成路径，再调用 `backend.audio()->playSe/playBgm`。
- `Stage` 的 cue 调度与 `onAfterRestore` 静默语义**不改**。BGM 的宿主同步统一为一条规则：
  **每次进入游戏（新游戏或读档，在 `load` / `onAfterRestore` 成功之后）按当前快照强制同步一次**
  ——`presentation().bgm_active` 为真则 `playBgm(asset_id, true, 0, loop)`，
  为假则 `playBgm("", false, 0, false)` 显式停止。这条规则同时解决三件事：新局若首节点未声明
  BGM，上一局残留的 BGM 必须停掉；读档恢复后持续 BGM 必须继续出声；Plus 返回标题 / Ended /
  Error 等**所有退出游戏循环的路径**，由 `runGame` 在返回前显式停一次 BGM，保证标题页不残留
  上一局音乐。同步是宿主行为，不算 Stage 重发 cue；SE 在任何同步中都不重发。
- **BGM 去重状态放后端 `AudioSink`**：`activeBgmPath()` 记录当前播放路径，`playBgm` 内部
  若请求路径与当前相同且 `play` 为真则跳过，避免每节点重复 fade-in；`main` 的注入回调
  只做 assetId → 路径解析并透传，不持有播放状态。

### 5.5 设置消费（`source/presentation/reading_pace.h`，新增 header-only 纯逻辑）

```cpp
namespace presentation {

struct ReadingSettings {
    int text_speed = 1;        // 0..3
    bool auto_advance = false;
    ReadingSettings() {}
    ReadingSettings(int speed, bool auto_) : text_speed(speed), auto_advance(auto_) {}
};

// 平台无关：给定设置与帧增量，给出 cue 时间倍率和是否该自动翻页
class ReadingPace {
public:
    explicit ReadingPace(const ReadingSettings &settings);
    void configure(const ReadingSettings &settings);
    int scaledDeltaMs(int delta_ms) const;   // text_speed → 倍率 0.5 / 1.0 / 1.5 / 2.0
    void observeInput(bool had_input);       // 有输入则重置停留计时
    // 必须传【原始】delta_ms，不是 scaledDeltaMs 的结果：阈值已按倍率换算，
    // 再喂缩放值会把速度效果平方放大。
    bool shouldAutoAdvance(int raw_delta_ms);
};

} // namespace presentation
```

- 阈值：每页基础停留 `1500 ms`，除以倍率（speed 0→3000ms、1→1500ms、2→1000ms、3→750ms）。
- `scaledDeltaMs` 传给 `Stage::advanceTime`，从而改变 `after_ms` cue 的触发节奏；
  **不改变正文的整段绘制方式**（逐字不进 M5）。
- `shouldAutoAdvance` 只在 `NeedAdvance` 且 `!finished()` 时由 `VnView::update` 调用；
  `NeedChoice` 不自动提交选项。触发后调用 `mStage.handle(StageInput::Advance)`。
- host 用例（新增 `tests/test_reading_pace.cpp`，由 `test_main.cpp` include）：
  `reading_pace_speed_scales_delta`、`reading_pace_speed_clamped`、
  `reading_pace_auto_advance_threshold`、`reading_pace_input_resets_timer`、
  `reading_pace_disabled_never_advances`。
- `main` 每次进入游戏前从 `settings_backend` 读 `settings`，构造 `ReadingSettings` 注入
  `VnView`；音量经 `backend.audio()->setVolumes(bgm, se)` 应用。设置页改动在本局不即时生效，
  下次进入游戏时读取（与 M4 的落盘时机一致）。

### 5.6 磁盘布局与日志

```
source/platform/
    platform_backend.h        ← 新增，平台无关接口（只含基础类型）
    switch_backend.h/.cpp     ← 新增，Switch 唯一 libnx 实现
    filesystem_provider.*     ← 既有，复用
    file_save_backend.*       ← 既有，复用（存档路径由 backend 给出）
source/presentation/
    reading_pace.h            ← 新增，平台无关纯逻辑
source/vnview.*               ← 改造：输入改 InputMask，回调注入
source/main.cpp               ← 改造：只依赖 Backend + 接口，去掉 switch.h/hid/applet
source/assets.*               ← 退化：romfs/hid 初始化迁出，仅留 SDL 工具
tests/test_reading_pace.cpp   ← 新增 5 个 host 用例
docs/galgame-authoring-guide.md ← §14 记录 M5 边界与 Switch 实机验证步骤
```

## 6. 验证计划

- host：`cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`，期望 189/189（现有 178 + ReadingPace 5 + BGM 去重 4 + VnView 契约 2）。
- Switch 三次构建：`make clean && make`、`make clean && make ROMFS=examples/sample_gamepack`、
  `make clean && make`，均 EXIT=0；`romfs/` 仅 `.gitkeep`。
- 静态边界检查：`grep -R "switch.h\|SDL2/" source/core source/presentation source/shell`
  无命中（注释里说明「不依赖」不算命中，按 M2 裁定）。
- 实机出声：把样例包 `.nro` 拷到 Switch，确认 BGM / SE 实际出声、读档恢复后 BGM 继续、
  Plus 返回标题后 BGM 停止；该步由用户在真机执行，本仓库交付止于构建成功。

## 7. 已知推迟项（非本里程碑）

- 桌面 / Web 后端（M6）：桌面用同一套 SDL 实现替换 `PlatformBackend`，Web 需设计
  Emscripten 虚拟文件系统与资源加载。
- 逐字 / 立绘 / video / 淡入：后续表现层增强。
- M4 遗留低危项：`SaveSettings` 忽略 Save 状态、warning 粘滞、`FileSaveBackend` 非原子写。

## 8. 留给实施者的决定

以下已由本设计锁定，不再留给实施者：M5 只做 Switch；接口不 include 平台头、用句柄与
语义输入；字体由 main 选路径、后端 `loadFont` 加载并持有；`text_speed` 是节奏倍率而非逐字；
BGM 进出游戏各强制同步一次（进入按快照播/停，退出一律停），去重状态在后端；音量 0..100
映射 SDL 0..128；停留阈值按倍率换算且 `shouldAutoAdvance` 收原始 delta；
新增纯逻辑单测由 `test_main.cpp` include。

以下实施者可按现场情况定，需在报告里说明：

- `assets.*` 中哪些函数保留、哪些并进 `switch_backend`，以「单一初始化点」为准。
- 音频缓存的失效时机与容量上限（建议按包切换清空，容量不做硬限制）。
- `ReadingPace` 放在 `presentation/` 还是平台无关工具目录；若改动路径需同步测试 include。
