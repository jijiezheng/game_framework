# M5 Platform Backend Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Deliver the first real Switch platform backend: move all libnx/romfs/sdmc/hid/applet calls out of `main.cpp` behind a `PlatformBackend` interface, make BGM/SE actually play through SDL_mixer, and make all four saved settings take effect — without changing core, presentation cue semantics, shell, or the manifest/storage contracts.

**Architecture:** `platform::PlatformBackend` is a header-only interface over opaque handles and semantic input bits; `platform::SwitchBackend` is the single libnx implementation and the only runtime file including `<switch.h>`. `VnView` switches to semantic input and injectable audio callbacks; a new header-only `presentation::ReadingPace` decides cue time scaling and auto-advance as pure logic. `main.cpp` becomes backend-driven orchestration with no SDL/libnx headers.

**Tech Stack:** C++11, SDL2 + SDL_mixer/libnx (Switch adapter only), nlohmann/json single header, CMake host tests, devkitPro Switch build.

**Spec:** `docs/superpowers/specs/2026-12-04-m5-platform-backend-design.md`

## Global Constraints

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` 错误码或 bool + 输出参数，不用异常。
- `source/core/`、`source/presentation/`、`source/shell/` 零平台头：不得 include SDL / libnx / `switch.h` / `assets.h`（注释里说明「不依赖」不算命中，M2 裁定）。
- `source/platform/`、`source/vnview.*`、`source/shellview.*` 是薄适配层，允许平台头。
- 容器用 `std::map` / `std::set` 保证确定性。
- manifest `format_version` 保持 `1`；存档键与前缀契约不变（设置 `settings`，每包 `packs/<pack_id>/`）。
- `Stage` cue 调度、`onAfterRestore` 静默语义、Plus 分流（游戏中返回标题 / 其余退出）不变。
- 新增 host 单测由 `tests/test_main.cpp` 直接 `#include`，不新增 CMake target。
- 既有 178 个单测保持全绿；本计划分四批新增 5 + 4 + 2 = 11 个用例，完成后共 189 个；Switch 默认 / 样例包 / 默认三次构建 EXIT=0；`romfs/` 仅 `.gitkeep`。
- 桌面 / Web 后端、逐字打字机、立绘、video、淡入不在本计划范围。

## Review Focus

- 字体路径全空或 `loadFont` 失败 → 不得把空字体喂给绘制/测宽回调，必须在进入游戏前 Fatal；设计已定案，靠 Task 6 的 Switch 冒烟与 Task 4 的句柄返回约定守住。
- BGM 跨局残留：新局首节点未声明 BGM 却仍响上一局音乐 → 进入游戏按快照强制播/停；无专门 host 单测（音频属平台层），靠 Task 3 的 `AudioSink` 去重与 Task 6 集成审查看守。
- `text_speed` 倍率被平方放大 → `shouldAutoAdvance` 必须收原始 delta；测试见 Task 1 `reading_pace_auto_advance_threshold` 与 `reading_pace_speed_scales_delta`。
- auto-advance 在 NeedChoice 误提交选项 → 只能在 NeedAdvance 调 `shouldAutoAdvance`；`ReadingPace` 本身不认识 Stage 模式，模式门控由 Task 4 代码审查与 Task 5 Switch 冒烟确认（无 host 单测，因 VnView 需 SDL 上下文）。
- 音频初始化失败 → `audio()` 返回 nullptr、静音继续而非 Fatal；host 无法真实调 `Mix_OpenAudio`，由 Task 5 的 null 检查与 Task 6 Switch 冒烟确认，不写假测试。
- 恢复存档后 BGM 静默重演与宿主续播混淆 → Stage 不改、宿主同步一次；既有 M4 `stage_attach` 用例保持全绿由 Task 4 全量验证覆盖，续播正确性由 Task 5/6 集成审查看守。

---

### Task 1: ReadingPace 平台无关纯逻辑

**Files:**
- Create: `source/presentation/reading_pace.h`（header-only）
- Modify: `tests/test_main.cpp`（追加 `#include "test_reading_pace.cpp"`）
- Test: `tests/test_reading_pace.cpp`

**Interfaces:**
- Consumes: 无（纯逻辑）。
- Produces:
  ```cpp
  namespace presentation {
  struct ReadingSettings {
      int text_speed;        // 0..3，默认 1
      bool auto_advance;     // 默认 false
      ReadingSettings();
      ReadingSettings(int speed, bool auto_);
  };
  class ReadingPace {
  public:
      explicit ReadingPace(const ReadingSettings &settings);
      void configure(const ReadingSettings &settings);
      int scaledDeltaMs(int delta_ms) const;   // 倍率 0.5/1.0/1.5/2.0，四舍五入到整数 ms
      void observeInput(bool had_input);        // true 时清零累计停留
      bool shouldAutoAdvance(int raw_delta_ms); // auto_advance 且累计 >= 阈值 → true 并清零
  };
  } // namespace presentation
  ```
  阈值：`speed 0/1/2/3 → 3000/1500/1000/750 ms`；`text_speed` 越界按 clamp 到 0..3 处理。

- [ ] **Step 1: 写失败测试**

在 `tests/test_reading_pace.cpp` 追加五个用例，均用 `TEST(name)` 宏：
- `reading_pace_speed_scales_delta`：`ReadingPace(ReadingSettings(0,false)).scaledDeltaMs(100)==50`；`(1,...)→100`；`(2,...)→150`；`(3,...)→200`。
- `reading_pace_speed_clamped`：`ReadingSettings(-5,false)` 与 `(9,false)` 构造后 `scaledDeltaMs(100)` 分别等于 `50` 与 `200`。
- `reading_pace_auto_advance_threshold`：`(1,true)` 依次断言 `shouldAutoAdvance(700)==false`（累计 700）、`shouldAutoAdvance(799)==false`（累计 1499）、`shouldAutoAdvance(1)==true`（累计 1500 命中并归零）、随后 `shouldAutoAdvance(1500)==true`（新一轮独立命中）。
- `reading_pace_input_resets_timer`：`(1,true)` 累计 `shouldAutoAdvance(1000)` 后 `observeInput(true)`，再 `shouldAutoAdvance(1000)` 返回 false，`shouldAutoAdvance(500)` 返回 true。
- `reading_pace_disabled_never_advances`：`(1,false)` 累计 `shouldAutoAdvance(10000)` 十次恒 false。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 编译失败（头文件不存在、类型未定义）。

- [ ] **Step 3: 实现**

在 `source/presentation/reading_pace.h` 按 Interfaces 实现：内部保留 `settings_`（clamp 后的副本）与累计毫秒 `elapsed_`；`scaledDeltaMs` 用整数乘法加分母除法（`speed 0 → delta/2`、`1 → delta`、`2 → delta*3/2`、`3 → delta*2`）；阈值按 `3000/(1+speed)` 的等价整表（0→3000、1→1500、2→1000、3→750）；`shouldAutoAdvance` 累加**传入的原始 ms**，达到阈值返回 true 并把累计归零，`auto_advance==false` 恒 false 且不计累计。

- [ ] **Step 4: 验证 GREEN**

Run: 同 Step 2。
Expected: 五个新用例 PASS，178 个既有用例全绿（总 183）。

- [ ] **Step 5: Commit**

```bash
git add source/presentation/reading_pace.h tests/test_reading_pace.cpp tests/test_main.cpp
git commit -m "feat: add platform-independent reading pace logic"
```

---

### Task 2: PlatformBackend 接口与 semantic input

**Files:**
- Create: `source/platform/platform_backend.h`（header-only 接口）

**Interfaces:**
- Consumes: 无。
- Produces: 以下签名，Task 3–6 必须逐字使用：
  ```cpp
  namespace platform {
  enum InputBit {
      kInputNone=0, kInputConfirm=1<<0, kInputCancel=1<<1, kInputUp=1<<2,
      kInputDown=1<<3, kInputLeft=1<<4, kInputRight=1<<5, kInputPlus=1<<6
  };
  typedef unsigned InputMask;
  class AudioSink {
  public:
      virtual ~AudioSink() {}
      virtual void playBgm(const std::string &path, bool play, int fade_ms, bool loop) = 0;
      virtual void playSe(const std::string &path, double volume) = 0;
      virtual void setVolumes(int bgm_0_100, int se_0_100) = 0;
      virtual const std::string &activeBgmPath() const = 0;
  };
  class PlatformBackend {
  public:
      virtual ~PlatformBackend() {}
      virtual bool init() = 0;
      virtual void shutdown() = 0;
      virtual bool running() = 0;
      virtual InputMask pollInput() = 0;
      virtual unsigned nowMs() = 0;
      virtual void present() = 0;
      virtual void *rendererHandle() = 0;
      virtual void *loadFont(const std::string &path, int pt_size) = 0;
      virtual AudioSink *audio() = 0;
      virtual bool readFile(const std::string &path, std::string &out) = 0;
      virtual const std::string &saveFilePath() = 0;
      virtual const std::string &logPath() = 0;
      virtual void log(const char *message) = 0;
  };
  } // namespace platform
  ```
  接口头只含 `<string>`，不 include SDL / libnx / `<switch.h>`；所有平台对象以 `void*` 句柄暴露。

- [ ] **Step 1: 建立接口头（无新行为测试）**

创建 `source/platform/platform_backend.h`，逐字实现 Interfaces 中的枚举与两个抽象类；`AudioSink::activeBgmPath` 为 const 成员函数。

- [ ] **Step 2: 编译验证**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 183/183 全绿（本任务纯新增头文件，不改既有行为）。
Run: `grep -REn "SDL2/|switch.h" source/platform/platform_backend.h`
Expected: 无输出。

- [ ] **Step 3: Commit**

```bash
git add source/platform/platform_backend.h
git commit -m "feat: define platform backend interface"
```

---

### Task 3: SwitchBackend 实现

**Files:**
- Create: `source/platform/switch_backend.h`、`source/platform/switch_backend.cpp`
- Create: `source/platform/bgm_dedup.h`（header-only 纯逻辑，只含 `<string>`，不 include 平台头）
- Test: `tests/test_switch_backend_contract.cpp`（由 `test_main.cpp` 追加 include；只测纯逻辑，不链接 switch_backend.cpp，因为后者含 `<switch.h>` 无法在 host 编译）
- 注意：`switch_backend.cpp` 由 Switch `Makefile` 的 `SOURCES := ... source/platform` 自动纳入构建，**不要**加进 `tests/CMakeLists.txt`。

**Interfaces:**
- Consumes: Task 2 的 `PlatformBackend` / `AudioSink` / `InputMask` 全部签名。
- Produces: `class SwitchBackend : public platform::PlatformBackend` 与内部 `class SwitchAudioSink : public platform::AudioSink`；`SwitchBackend()` 构造不做 IO，`init()` 才初始化平台。`switch_backend.h` 只 include `platform_backend.h` 与标准头，**不得** include `<switch.h>` 或 SDL 头（libnx 调用只在 .cpp）。
- 去重判定放 `source/platform/bgm_dedup.h` 的 header-only 纯函数 `inline bool ShouldPlayBgm(const std::string &requested, const std::string &active, bool play)`：`play && !requested.empty() && requested == active` 时返回 false，否则 true。

- [ ] **Step 1: 写失败测试**

在 `tests/test_switch_backend_contract.cpp` 追加（include `platform/bgm_dedup.h`）：
- `switch_backend_same_bgm_is_deduped`：`ShouldPlayBgm("a.wav","a.wav",true)==false`。
- `switch_backend_new_bgm_is_played`：`ShouldPlayBgm("b.wav","a.wav",true)==true`。
- `switch_backend_stop_is_always_applied`：`ShouldPlayBgm("a.wav","a.wav",false)==true`。
- `switch_backend_empty_request_never_plays`：`ShouldPlayBgm("","a.wav",true)==true`（空路径视为停止/清场，不去重）。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 编译失败（`ShouldPlayBgm` 不存在）。

- [ ] **Step 3: 实现 `SwitchBackend`**

`init()` 顺序：SDL video（窗口 1280×720，优先 SOFTWARE 再 ACCELERATED）→ `romfsInit()` → `TTF_Init()` → `SDL_InitSubSystem(SDL_INIT_AUDIO)` → `Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048)` + `Mix_AllocateChannels(8)` → `hidInitialize()` + `hidSetSupportedNpadStyleSet(0x1FF)` + `padInitializeDefault()`。任一 video/romfs 失败返回 false；音频子系统或 `Mix_OpenAudio` 失败**不致命**，记日志并设 `audio_ok_=false`，此时 `audio()` 返回 `nullptr`，main 侧静音继续（设计 §5.2 定案）。

`pollInput()`：`padUpdate` + `padGetButtonsDown` 后按 Task 2 枚举映射 A/B/方向键/Plus；`running()` = `appletMainLoop()`；`nowMs()` = `SDL_GetTicks()`；`present()` = `SDL_RenderPresent(renderer_)`；`rendererHandle()` 返回 `renderer_`；`loadFont(path,size)` 用 `TTF_OpenFont` 并存入成员 `fonts_` 列表，失败返回 nullptr 且记日志；`shutdown()` 逆序释放字体/音乐/音效/mixer/TTF/romfs/renderer/window，`SDL_Quit()`，句柄置空，可重复调用安全。

`AudioSink` 实现：`playBgm` 先按 `ShouldPlayBgm(path, active_, play)` 去重；`play=true` 时 `Mix_LoadMUS(path)`（缓存于 `std::map`）+ `Mix_FadeInMusic(music, loop? -1 : 0, fade_ms)`，`play=false` 时 `Mix_FadeOutMusic(fade_ms)`（fade_ms=0 用 `Mix_HaltMusic()`）并清空 `active_`；`playSe` 用 `Mix_LoadWAV` 缓存 + `Mix_PlayChannel(-1, chunk, 0)`，volume 0..100 → SDL 0..128（`Mix_VolumeChunk(chunk, mapped)`）；`setVolumes` 用 `Mix_VolumeMusic(mapped)` 与 `Mix_Volume(-1, mapped)`；`activeBgmPath()` 返回 `active_`。`loadFont`/音频缓存按路径复用，按包切换由 main 在切包时调用 `audio()` 的 stop 逻辑清场。

`readFile` 用 `FilesystemResourceProvider` 同语义 stdio；`saveFilePath()/logPath()` 分别返回 `sdmc:/game_dev_save.json` 与 `sdmc:/game_dev.log`；`log()` 写日志并立即 fflush。

- [ ] **Step 4: 验证 GREEN**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 四个新用例 PASS，183 既有用例全绿（总 187）。
Run: devkitPro 编译验证（仅编译，不运行）：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"`
Expected: EXIT=0（`main.cpp` 尚未接线，本任务仅确认新文件参与 Switch 构建且无平台头违规）。

- [ ] **Step 5: Commit**

```bash
git add source/platform/switch_backend.h source/platform/switch_backend.cpp source/platform/bgm_dedup.h tests/test_switch_backend_contract.cpp tests/test_main.cpp
git commit -m "feat: implement Switch platform backend"
```

---

### Task 4: VnView 输入解耦与音频回调注入

**Files:**
- Modify: `source/vnview.h`、`source/vnview.cpp`
- Modify: `source/shellview.h`、`source/shellview.cpp`
- Test: `tests/test_vnview_contract.cpp`（由 `test_main.cpp` 追加 include；仅测平台无关回调注入的形状，不构造 SDL 对象）

**Interfaces:**
- Consumes: Task 2 `platform::InputMask`；Task 3 `SwitchBackend::rendererHandle()/loadFont()` 返回的 `void*` 句柄；既有 `presentation::Stage` 构造签名与 `presentation::ReadingPace`。
- Produces: 新 `VnView` 构造函数（签名见下）；`void VnView::update(platform::InputMask down, float dt)`；`ShellViewRenderer(void *ren, void *font)` 构造（内部 static_cast 到 SDL 类型）。

  ```cpp
  VnView(void *ren, void *font,
         ResolveAssetPathFn resolve_asset, void *resolve_context,
         presentation::PlaySeFn play_se, void *se_context,
         presentation::PlayBgmFn play_bgm, void *bgm_context,
         const presentation::ReadingSettings &reading_settings);
  ```
  `presentation::PlaySeFn` / `PlayBgmFn` 定义于 `source/presentation/cue.h` / `stage.h`（`PlayBgmFn` 含 asset_id/play/fade_ms/loop/context）。仍保留旧的 4 参构造（内部注入日志回调 + 默认 ReadingSettings）以免破坏既有用例。

- [ ] **Step 1: 写失败测试**

在 `tests/test_vnview_contract.cpp` 追加：
- `vnview_reading_pace_settings_default`：默认 `ReadingSettings()` 的 `text_speed==1 && !auto_advance`。
- `vnview_injected_callbacks_shape`：定义一个 `struct Shot { static void se(const std::string&,double,void*); static void bgm(const std::string&,bool,int,bool,void*); };`，断言两个函数指针可赋给 `presentation::PlaySeFn` / `PlayBgmFn` 且调用后记录到静态变量（验证签名兼容，不构造 VnView）。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 编译失败（读取设置类型/回调签名引用未定义或形状不符）。

- [ ] **Step 3: 实现输入与回调解耦**

`vnview.h`：去掉 `<switch.h>` include；构造函数改为 Interfaces 所列 9 参签名并保留 4 参重载；`update` 改为 `void update(platform::InputMask down, float dt)`；新增成员 `presentation::ReadingPace mPace`。`vnview.cpp`：`update` 用 `down & platform::kInputConfirm/Cancel/Up/Down` 替换 `HidNpadButton_*`；每帧先 `mPace.observeInput(down != platform::kInputNone)`；`mStage.advanceTime(mPace.scaledDeltaMs(ms))`；仅在 `NeedAdvance` 且 `!finished()` 时用原始 `ms` 调 `mPace.shouldAutoAdvance(ms)`，命中则 `mStage.handle(StageInput::Advance)`；默认 4 参构造仍注入日志回调（保留 host 行为）。`configure` 用注入的 `ReadingSettings` 初始化 `mPace`。

`shellview.h/.cpp`：构造函数入参改 `void *ren, void *font` 并在初始化列表 `static_cast<SDL_Renderer*>` / `static_cast<TTF_Font*>`；`render` 逻辑不变，`font==nullptr` 时只清屏的既有保护不变。

- [ ] **Step 4: 验证 GREEN**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 两个新用例 PASS，187 既有用例全绿（总 189）。
Run: `grep -REn "switch.h|HidNpadButton|PadState" source/vnview.h source/vnview.cpp`
Expected: 无输出。

- [ ] **Step 5: Commit**

```bash
git add source/vnview.h source/vnview.cpp source/shellview.h source/shellview.cpp tests/test_vnview_contract.cpp tests/test_main.cpp
git commit -m "feat: decouple VnView input and inject audio callbacks"
```

---

### Task 5: main 改用后端编排 + 真实音频与设置消费

**Files:**
- Modify: `source/main.cpp`
- Modify: `source/assets.h`、`source/assets.cpp`（删除 romfs / mixer 初始化，保留纹理/字体/音效工具）

**Interfaces:**
- Consumes: Task 2 `PlatformBackend` 全接口；Task 3 `SwitchBackend`；Task 4 `VnView` 9 参构造、`update(InputMask,float)`、`ShellViewRenderer(void*,void*)`；Task 1 `ReadingPace`；既有 `shell::detail::LoadSettings(SaveBackend&)`（`shell.h` 中位于 `namespace detail`，返回 `ShellSettings{text_speed,bgm_volume,se_volume,auto_advance}`）。
- Produces: 无对外新接口；本任务交付可构建的 Switch 入口。

- [ ] **Step 1: 改造 main 的平台初始化**

删除 `#include <SDL2/SDL.h>` 与 `#include <switch.h>`，改为 `#include "platform/switch_backend.h"`。用 `SwitchBackend backend; if (!backend.init()) { return 1; }`（日志用 `backend.log`）；字体改为 `void *font_handle = backend.loadFont(chosen_font, kFontSize)`，原 `resolveContainerPath` / `ChooseShellFont` / `ResolvePackFont` 逻辑保持不动，`TTF_CloseFont` 调用删除（由 backend shutdown 统一释放）。`appletMainLoop()` → `backend.running()`；`SDL_GetTicks()` → `backend.nowMs()`；`SDL_RenderPresent(ren)` → `backend.present()`；`padUpdate/padGetButtonsDown/HidNpadButton_*` → 每帧一次 `platform::InputMask down = backend.pollInput()`，Shell 与 VnView 分别消费。退出路径调用 `backend.shutdown()` 替代 `assetsShutdown/SDL_DestroyRenderer/SDL_DestroyWindow/SDL_Quit`。

- [ ] **Step 2: 接线真实音频与设置消费**

在 `runGame` 注入两个 lambda 风格的静态回调（C++11 函数指针要求无捕获）：context 指向一个含 `PlatformBackend*`、`const GamePack*` 与 `AssetResolveContext*` 的小结构；回调内用 `resolveAssetPath` 把 asset_id 解析成完整路径，再调 `backend->audio()->playSe/playBgm`。构造 `VnView` 时用 Task 4 的 9 参构造传入回调与 `ReadingSettings settings = shell::detail::LoadSettings(settings_backend)`。进入游戏成功后按快照强制同步 BGM：`bgm_active` 为真则解析 `bgm_asset_id` 并 `playBgm(path,true,0,loop)`，为假则 `playBgm("",false,0,false)`；`runGame` 返回前一律 `playBgm("",false,0,false)`（Plus / Ended / Error 全退出路径）。进入游戏前调 `backend.audio()->setVolumes(settings.bgm_volume, settings.se_volume)`（audio() 为 null 时跳过）。

- [ ] **Step 3: assets.* 退化**

删除 `assets.cpp` 中的 `romfsInit/romfsExit` 与 mixer 初始化（`assetsInit/assetsShutdown` 整体移除），保留 `loadTexture/loadFont/playSound/drawText` 等纯 SDL 工具；`logStep` 从 `assets.*` 移除，改用 `backend.log`。检查 `source/vnview.cpp` 与 `source/shellview.cpp` 对 `assets.h` 的 include 只用到 `drawText`/`loadTexture`/`wrapText`，如有 `assetsInit/logStep` 调用须改为不调用。

- [ ] **Step 4: 全量验证**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 189/189 全绿。
Run: `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make"`
Expected: 三次 EXIT=0，`romfs/` 仅 `.gitkeep`。
Run: `grep -REn "switch.h|SDL2/" source/core source/presentation source/shell`
Expected: 无输出（注释里说明「不依赖」不算命中）。

- [ ] **Step 5: Commit**

```bash
git add source/main.cpp source/assets.h source/assets.cpp
git commit -m "feat: drive main through platform backend with real audio"
```

---

### Task 6: 文档同步与最终审查

**Files:**
- Modify: `docs/galgame-authoring-guide.md`（新增 §14：M5 边界与 Switch 实机验证步骤）
- Modify: `docs/superpowers/plans/2026-12-04-m5-platform-backend.md`（本计划的状态/结论注记，可选）

**Interfaces:**
- Consumes: 本计划 Task 1–5 的产出。

- [ ] **Step 1: 更新作者指南**

新增 §14，写明：M5 已交付 Switch 真后端（`switch.h`/hid/romfs/sdmc 只在 `source/platform/switch_backend.*`），BGM/SE 经 SDL_mixer 出声、`text_speed` 是节奏倍率（非逐字）、`auto_advance` 仅 NeedAdvance 生效、BGM 进出游戏各同步一次；桌面/Web 后端与逐字/立绘/video/淡入归 M6 或后续；实机验证步骤为「用 `make ROMFS=examples/sample_gamepack` 构建 → 拷贝 `.nro` → hbmenu 按住 R 启动 → 确认 BGM/SE 出声、Plus 返回标题后 BGM 停止、读档恢复后 BGM 继续」。同步修正正文里「真实包加载留到 M5」的过时表述为「M5 已支持，用 `packs/index.json` 挂载」。

- [ ] **Step 2: 全量复验**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 189/189 全绿。
Run: `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"`
Expected: EXIT=0。

- [ ] **Step 3: Commit**

```bash
git add docs/galgame-authoring-guide.md
git commit -m "docs: record M5 platform backend boundary and switch verification"
```
