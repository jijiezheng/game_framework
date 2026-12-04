# M6 Presentation Completion Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Close the four gaps left by M0–M5: in-game slot saving, per-character text reveal with `at_char` cues, character/CG rendering, and voice playback — without moving presentation state into `core` or breaking the platform-neutral boundaries.

**Architecture:** A new header-only `presentation::Typewriter` computes how many UTF-8 characters are visible from scaled elapsed milliseconds; `VnView` owns it and converts its page-local count into the global `charIndex` that `Stage::revealChars` already understands. Voice is injected through a new `PlayVoiceFn` callback on `Stage` and forwarded from `VnView`, paralleling the existing SE/BGM callbacks. Saving is a new `ShellMode::SaveGame` entered from the game loop via a new `kInputSave` bit, with `main` performing the actual `CommitSlotSave`.

**Tech Stack:** C++11, SDL2 + SDL_mixer/libnx (Switch adapter only), CMake host tests, devkitPro Switch build.

**Spec:** `docs/superpowers/specs/2026-12-04-m6-presentation-completion-design.md`

## Global Constraints

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` 错误码或 bool + 输出参数，不用异常。
- `source/core/`、`source/presentation/`、`source/shell/` 零平台头：不得 include SDL / libnx / `switch.h` / `assets.h`。
- `source/platform/`、`source/vnview.*`、`source/shellview.*` 是薄适配层，允许平台头；`switch_backend.cpp` 仍是唯一 include `<switch.h>` 的运行时文件；`main.cpp` 零 SDL/libnx 类型、零 `sdmc:` 字面。
- 容器用 `std::map` / `std::set` 保证确定性；立绘按 slot 字典序绘制。
- 不改 `tests/CMakeLists.txt`；新单测由 `tests/test_main.cpp` 直接 `#include`。
- `Stage` 的 `StageInput` 枚举与 `handle()` 语义不变；`onAfterRestore` / `replaySnapshot` 静默（不重播语音、SE、BGM）不变；Plus 语义不变（游戏中返回标题 / 其余退出）。
- `CommitSlotSave` / `LoadSlotSave` 的 JSON 契约不变；存档不含逐字游标；设置仍用全局 `settings` 键、槽位按 `packs/<pack_id>/` 隔离。
- 新语义输入位固定为 `kInputSave = 1<<7`（Switch X 键）；`InputMask` 既有 7 个位值不变。
- 基线：既有 **190** 个 host 单测全绿；本计划新增 **16** 个用例（Task 1: 8、Task 2: 2、Task 3: 2、Task 4: 4），完成后 **206** 个；Switch 默认 / 样例包 / 默认三次 `make` EXIT=0；`romfs/` 仅 `.gitkeep`。
- video、`title_card` / `screen_effects` 绘制、背景淡入、桌面 / Web 后端、独立语音音量、逐字游标存档均归 M7，不在本计划范围。

## Review Focus

以下五类是规格暗示但没有任何单一任务的正常路径会覆盖、最容易在实际使用中咬人的输入/条件。每类都钉在拥有该代码的任务上。

- `charIndex = 0` 的歧义：`content.h` 把 `charIndex <= 0` 一律解析为 0，无法区分「未指定」与「第 1 个字符」。Task 1 的 `typewriter_char_index_zero_counts_as_first` 锁定触发语义，Task 6 在作者指南补「从 1 起、写 0 等价于 1」。
- 多字节 UTF-8 被截断半个：`VisiblePrefix` 若按字节切，中文会出乱码。Task 1 的 `typewriter_visible_prefix_multibyte` 断言中文字符不被切半。
- 「立即全显本页」误用 `onInstantReveal(false)` 会补播后续页 cue：Task 1 的 `typewriter_page_local_reveal_keeps_later_cues_silent` 锁定「只全显本页」不碰后续页；Task 5 代码用 `revealChars(globalEnd)` 而非 `onInstantReveal`，靠该测试 + 签名审查看守。
- 保存菜单停留时间回灌游戏：返回游戏瞬间若 `dt` 累积菜单时长会误触发自动翻页。Task 6 显式每帧刷新 `last_ticks` 且菜单内不调 `view.update()`；`main` 需真实平台后端，无 host 单测，靠代码审查 + Switch 冒烟确认。
- SE 抢占语音 channel 0 导致语音被打断：`Mix_ReserveChannels(1)` 漏写即复现。Task 2 的 Switch 实现必须保留通道 0，host 无法调 `Mix_OpenAudio`，靠代码审查 + 真机确认；`playSe` 仍用 `-1` 自动分配。

---

### Task 1: 打字机纯逻辑与文本截断

**Files:**
- Create: `source/presentation/typewriter.h`（header-only）
- Modify: `tests/test_main.cpp`（追加 `#include "test_typewriter.cpp"`，放在 `#include "test_stage.cpp"` 之后）
- Test: `tests/test_typewriter.cpp`

**Interfaces:**
- Consumes: `presentation::detail::Utf8CharBytes`（`source/presentation/stage.h:73`，包含该头即可复用，不另写 UTF-8 判定）。
- Produces:
  ```cpp
  namespace presentation {
  struct Typewriter {
      std::size_t total;      // 本页可见字符数
      std::size_t revealed;   // 本页已显字符数，<= total
      long long carry_ms;     // 不足一个字符的余量
      void configure(std::size_t chars);        // 换页/换节点：total=chars, revealed=0, carry_ms=0
      void revealAll();                         // revealed = total
      bool completed() const;                   // revealed >= total
      std::size_t advance(int scaled_delta_ms); // 返回本次新增字符数，钳制 revealed <= total
  };
  // 三个纯函数，lines 为 Stage::displayLines()，page_size 为 Stage::pageSize()
  std::size_t PageCharOffset(const std::vector<std::string>& lines,
                             std::size_t page, std::size_t page_size);
  std::size_t PageCharCount(const std::vector<std::string>& lines,
                            std::size_t page, std::size_t page_size);
  std::vector<std::string> VisiblePrefix(const std::vector<std::string>& lines,
                                         std::size_t global_revealed);
  } // namespace presentation
  ```
- 速率常量：基准 30 字符/秒 → `1000 / 30` 毫秒出一个字符（整数除法，得 33）。
- `advance()`：`carry_ms += scaled_delta_ms`；每满 33 出一个字符；**钳制** `revealed <= total`，超出部分的余量归零；返回实际新增数（不得返回被钳制掉的数量）。
- `VisiblePrefix` 参数为**全局** UTF-8 字符序号；返回与 `lines` 等长的子串集合，用 `Utf8CharBytes` 逐字符前进，禁止按字节切。

- [ ] **Step 1: 写失败测试**

在 `tests/test_typewriter.cpp` 新建以下用例（用 `TEST(name)` 宏 + `CHECK`，同 TU 可复用 `test_stage.cpp` 的 `MakeStageGraph` / `FixedMeasure` / `PlayRecord` / `RecordPlay`，include 顺序已在 Global Constraints 固定）：
- `typewriter_defaults_and_configure`：`Typewriter t;` 初始 `total==0`、`revealed==0`、`completed()==true`；`t.configure(5)` 后 `total==5`、`revealed==0`、`carry_ms==0`、`completed()==false`。
- `typewriter_advance_thirty_cps`：`configure(10)`；`advance(33)==1`、`advance(32)==0`、`advance(1)==1`，`revealed()==2`。
- `typewriter_advance_clamps_to_total`：`configure(3)`；`advance(1000)==3`、`revealed()==3`、再次 `advance(100)==0`。
- `typewriter_reveal_all`：`configure(4); revealAll();`，`completed()==true`、`revealed()==4`、`advance(100)==0`。
- `typewriter_page_offset_and_count_utf8`：`lines={"你好世界","abc","测试"}`、`page_size=2` → `PageCharOffset(lines,0,2)==0`、`PageCharCount(lines,0,2)==7`、`PageCharOffset(lines,1,2)==7`、`PageCharCount(lines,1,2)==2`（中文按字符而非字节计）。
- `typewriter_visible_prefix_multibyte`：同上 `lines`，`VisiblePrefix(lines,5)` 等于 `{"你好世界","a",""}`；`VisiblePrefix(lines,9)` 三个元素均为完整原串（不得出半个汉字）。
- `typewriter_char_index_zero_counts_as_first`：用 `MakeStageGraph` 构造 `seList` 含一条 `at_char charIndex=1` 的 cue；`Stage` 注入 `RecordPlay`，`stage.revealChars(1)` 后该 cue 已触发（作者指南后续说明写 0 等价于 1）。
- `typewriter_page_local_reveal_keeps_later_cues_silent`：用 `MakeStageGraph` 构造**单节点 30 个 ASCII 字符**文本（`FixedMeasure` 按字节数×10 计宽）加一条 `at_char charIndex=20` 的 `se_later`（`onSkipPolicy=play_all`）；`Stage` 用 `StageLayout{140, 1, 1}` —— 每行 14 字符、每页 1 行，故 `displayLines()` 为 3 行、每页 14 字符（末页 2 字符）。断言顺序：① `revealChars(PageCharOffset(lines,0,1)+PageCharCount(lines,0,1))`（全局 14）后 `se_later` **不**触发——这是「只全显本页不得用 `onInstantReveal(false)` 补播后续页 cue」的核心回归锁；② `handle(Advance)` 翻到 page 1；③ `revealChars(PageCharOffset(lines,1,1)+PageCharCount(lines,1,1))`（全局 28）后 `se_later` 触发一次。若实现改成 `onInstantReveal(false)`，步骤①就会提前补播导致断言失败。

- [ ] **Step 2: 验证 RED**

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && ./tests/build/core_tests.exe | tail -n 5
```
Expected: 编译失败，报找不到 `presentation/typewriter.h`（新 include 尚未创建）。

- [ ] **Step 3: 实现 `source/presentation/typewriter.h`**

按 Produces 块写全部接口；`PageCharOffset` / `PageCharCount` 用 `detail::Utf8CharBytes` 逐字符累加，`VisiblePrefix` 同法逐字符 substr。`configure` 在 `chars==0` 时令 `completed()` 为 true，避免空文本页永远打不完。

- [ ] **Step 4: 验证 GREEN**

重跑 Step 2 命令。Expected: 全部用例 PASS，输出 `206` 尚未达到（当前基线 190 + 8 = 198），无 `[FAIL]`。

- [ ] **Step 5: Commit**

```bash
git add source/presentation/typewriter.h tests/test_typewriter.cpp tests/test_main.cpp
git commit -m "feat: add header-only typewriter and visible-prefix logic"
```

---

### Task 2: 平台输入位与语音后端

**Files:**
- Modify: `source/platform/platform_backend.h`（`kInputSave` + `AudioSink::playVoice`）
- Modify: `source/platform/switch_backend.h` / `source/platform/switch_backend.cpp`
- Modify: `tests/test_switch_backend_contract.cpp`
- Test: `tests/test_switch_backend_contract.cpp`（追加用例）

**Interfaces:**
- Consumes: `MapVolume`（`switch_backend.cpp:33`，0..100 → 0..128）、`ShouldPlayBgm`（`platform/bgm_dedup.h`）。
- Produces:
  ```cpp
  namespace platform {
  enum InputBit { /* 既有 7 位不变 */, kInputSave=1<<7 };
  class AudioSink {
      // 既有 4 个纯虚函数不变
      virtual void playVoice(const std::string &path, bool interrupt_previous) = 0;
  };
  }
  ```
  `SwitchBackend::SwitchAudioSink` 必须同步实现 `playVoice`，否则 `main` 持有的指针无法实例化。

- [ ] **Step 1: 写失败测试**

在 `tests/test_switch_backend_contract.cpp` 追加两个用例：
- `input_mask_save_bit_is_distinct`：`platform::kInputSave==128`，且与 `kInputConfirm|kInputCancel|kInputUp|kInputDown|kInputLeft|kInputRight|kInputPlus` 按位与均为 0。
- `audio_sink_has_voice_interface`：声明一个最小 `struct VoiceProbe : platform::AudioSink` 实现全部 5 个纯虚（含 `playVoice`），实例化并把 `playVoice` 调用记入静态变量；断言调用后 `path` 与 `interrupt_previous` 被正确记录。**不要**构造 `SwitchBackend`（host 不能链接 `<switch.h>`）。

- [ ] **Step 2: 验证 RED**

重跑 Task 1 Step 2 的 build/run 命令。Expected: 编译失败，`kInputSave` 未定义、`playVoice` 非 `AudioSink` 成员。

- [ ] **Step 3: 实现平台接口与 Switch 后端**

1. `platform_backend.h`：按 Produces 块加位与纯虚函数。
2. `switch_backend.cpp`：`pollInput()` 追加 `HidNpadButton_X → kInputSave`（与既有映射并列，`hidKeysDown` 同帧结果）。
3. `init()` 在 `Mix_OpenAudio` 成功后调用一次 `Mix_ReserveChannels(1)`（保留 channel 0 专供语音，SE 用 `-1` 不会占用）。
4. `SwitchAudioSink` 新增 `int se_volume_ = 80`（成员），`setVolumes()` 同时更新它；新增独立 `std::map<std::string, Mix_Chunk*> voice_chunks_`，**不复用** SE 的 `chunks_`，避免 SE 的 `Mix_VolumeChunk` 改变语音音量。
5. `playVoice(path, interrupt_previous)`：空路径直接 return；`Mix_LoadWAV` 失败则 `owner_->log(...)` 并 return（**不 Fatal**）；`interrupt_previous` 时 `Mix_HaltChannel(0)`；播放前 `Mix_Volume(0, MapVolume(se_volume_))`；`Mix_PlayChannel(0, chunk, 0)`。
6. `clear()`（shutdown 路径）释放 `voice_chunks_`，与既有 `musics_` / `chunks_` 同法。

- [ ] **Step 4: 验证 GREEN**

重跑 build/run。Expected: 全部 PASS（当前 200），无 `[FAIL]`。
再做 Switch 冒烟：
```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make" 2>&1 | tail -n 8
```
Expected: `EXIT=0`（以 `PIPESTATUS[0]` 判定）。

- [ ] **Step 5: Commit**

```bash
git add source/platform/platform_backend.h source/platform/switch_backend.h source/platform/switch_backend.cpp tests/test_switch_backend_contract.cpp
git commit -m "feat: add save input bit and voice sink backend"
```

---

### Task 3: Stage 语音回调注入

**Files:**
- Modify: `source/presentation/stage.h`
- Modify: `tests/test_main.cpp`（追加 `#include "test_voice_contract.cpp"`）
- Test: `tests/test_voice_contract.cpp`（新）

**Interfaces:**
- Consumes: `ContentView::audio.voice`（`source/presentation/content.h:70`，字段 `asset_id` / `interrupt_previous` / `present`）。
- Produces:
  ```cpp
  namespace presentation {
  typedef void (*PlayVoiceFn)(const std::string &asset_id,
                              bool interrupt_previous, void *context);
  // Stage 构造尾参追加（既有参数默认值不变）：
  //   PlayVoiceFn play_voice = nullptr, void *voice_context = nullptr
  }
  ```
- 触发点：`applyStep()` 内在 BGM 分支之后、`mCues.configure` 之前，`voice.present && mPlayVoice != nullptr` 时调用一次；`replaySnapshot()` / `onAfterRestore()` **不**调用。

- [ ] **Step 1: 写失败测试**

在 `tests/test_voice_contract.cpp` 新增：
- `stage_voice_fires_on_apply_step`：`MakeStageGraph` 构造 `audio.voice = {"assetId":"voice_A","interruptPrevious":false}` 的节点；`Stage` 用既有 5 参构造 + 新增 `RecordVoice, &record`；`stage.load(graph)` 后断言 `record.asset=="voice_A"`、`record.interrupt==false`、调用次数 1。
- `stage_voice_silent_on_restore`：用 `MakeChoiceChain` 让第二个节点带 voice；先 `load()` 走到后节点记录次数；用 `test_stage.cpp` 的 `PrepareRestoreStage` / `RestoreFixture`（同 TU 可见）构造 step，`stage.onAfterRestore(fixture.step)` 后断言语音调用次数**未增加**。

复用 `test_stage.cpp` 的 `PlayRecord` / `FixedMeasure`；新增 `struct VoiceRecord { std::string asset; bool interrupt; int count; }` 与 `void RecordVoice(...)`。

- [ ] **Step 2: 验证 RED**

重跑 build/run。Expected: 编译失败，`PlayVoiceFn` 未定义 / Stage 构造参数过多。

- [ ] **Step 3: 实现 Stage 侧回调**

在 `stage.h` 加 typedef、两个成员与构造尾参；在 `applyStep()` 加触发分支。`onAfterRestore()` 保持原样（不触发语音）。默认 `nullptr` 保证既有 190 例的构造调用全部不变。

- [ ] **Step 4: 验证 GREEN**

重跑 build/run。Expected: 全部 PASS（当前 202），无 `[FAIL]`。

- [ ] **Step 5: Commit**

```bash
git add source/presentation/stage.h tests/test_voice_contract.cpp tests/test_main.cpp
git commit -m "feat: inject voice callback into Stage applyStep"
```

---

### Task 4: Shell 保存模式

**Files:**
- Modify: `source/shell/shell.h`
- Modify: `tests/test_shell.cpp`
- Test: `tests/test_shell.cpp`（追加用例）

**Interfaces:**
- Consumes: `detail::kLoadItemCount`（`shell.h:61`，3 个槽位）、`setSlotOccupancy`（`shell.h:223`）。
- Produces:
  ```cpp
  enum class ShellMode { /* 既有 */, SaveGame, /* 既有 */ };
  enum class ShellActionKind { /* 既有 */, SaveGame, /* 既有 */ };
  void enterSaveGame();                              // 仅 Game 态有效；否则无操作
  void notifySaveDone();                             // 回 Game，清 hint/error/items
  void notifySaveFailed(const std::string &reason);  // 保持 SaveGame，view().error=reason
  ```
  `ShellAction()` 默认值必须保留 `kind=None` / `slot=-1`（既有调用点依赖）。

- [ ] **Step 1: 写失败测试**

在 `tests/test_shell.cpp` 追加四个用例（复用既有 `MemorySaveBackend` / `BootOnePack` / `MoveDown` helper）：
- `shell_save_game_enters_from_game_only`：Title 态调 `enterSaveGame()` 后 mode 仍 Title；进入 Game 后调用，mode==SaveGame、`items.size()==3`、cursor==0。
- `shell_save_confirm_yields_slot_and_stays`：`setSlotOccupancy(true,false,false)`；SaveGame 态 Down 一次 → Confirm，断言 `action.kind==ShellActionKind::SaveGame`、`action.slot==1`、`action.pack_root` 非空，且 mode 仍 SaveGame（等 `main` 落盘结果）。
- `shell_save_cancel_returns_to_game`：SaveGame 态 Cancel → mode==Game、`items.empty()`。
- `shell_save_failed_keeps_menu_with_reason`：`notifySaveFailed("写入失败")` 后 mode 仍 SaveGame、`view().error=="写入失败"`；`notifySaveDone()` 后 mode==Game、error/hint 清空。

- [ ] **Step 2: 验证 RED**

重跑 build/run。Expected: 编译失败，`ShellMode::SaveGame` / `enterSaveGame` 未定义。

- [ ] **Step 3: 实现 Shell 保存模式**

1. 两个 enum 追加 `SaveGame`（`ShellActionKind` 必须先于 `ShellAction` 定义，既有顺序不动）。
2. 抽出私有 `void EnterGame()`：`mode=Game; items.clear(); cursor=0; error.clear(); hint.clear();`；把 `OnConfirm()` 的 Title case 0 与 LoadGame case 末尾的重复代码替换为调用它。
3. `enterSaveGame()`：`if (view_.mode != Game) return;`，切 SaveGame、`RebuildLoadItems()`、cursor=0、error.clear()、hint="A: 保存　B: 返回"。
4. `notifySaveDone()`：`EnterGame()`。
5. `notifySaveFailed(reason)`：`view_.error=reason;`（不改 mode）。
6. `setSlotOccupancy()`：刷新条件由 `if (mode==LoadGame)` 改为 `mode==LoadGame || mode==SaveGame`，使保存后占用即时可见。
7. `OnConfirm()` 加 `case ShellMode::SaveGame`：cursor 有效时产出 `SaveGame{slot}`，`pack_root=selected_pack_root_`，**保持** SaveGame mode；`OnCancel()` 加 `case SaveGame: EnterGame(); break;`。

- [ ] **Step 4: 验证 GREEN**

重跑 build/run。Expected: 全部 PASS（当前 206），无 `[FAIL]`。

- [ ] **Step 5: Commit**

```bash
git add source/shell/shell.h tests/test_shell.cpp
git commit -m "feat: add in-game save menu mode to Shell"
```

---

### Task 5: VnView 逐字、立绘/CG 与语音转发

**Files:**
- Modify: `source/vnview.h`
- Modify: `source/vnview.cpp`
- Test: 本任务不新增 host 用例（`VnView` 需 SDL 上下文）；由 Task 1 的纯函数测试 + 编译签名 + `grep` 验收，按设计 §6.1 的既有做法。

**Interfaces:**
- Consumes: Task 1 的 `Typewriter` / `PageCharOffset` / `PageCharCount` / `VisiblePrefix`；Task 3 的 `presentation::PlayVoiceFn`；`Stage::presentation()`（`stage.h:301`）的 `characters` / `cg_asset_id`。
- Produces:
  ```cpp
  // VnView 新构造（旧 4 参与 9 参保留并委托为 nullptr 尾参）
  VnView(void *ren, void *font, ResolveAssetPathFn, void*,
         presentation::PlaySeFn, void*, presentation::PlayBgmFn, void*,
         const presentation::ReadingSettings&,
         presentation::PlayVoiceFn play_voice = nullptr,
         void *voice_context = nullptr);
  void revealAllText();   // 打字机置 completed + 用本页末全局序号调 Stage::revealChars
  ```
- 每帧固定顺序：`stage.advanceTime(scaled_ms)` → `typewriter.advance(scaled_ms)` → 有新增字符则 `stage.revealChars(PageCharOffset + revealed)` → 渲染截断。
- 换页/换节点检测用 `(node_id, page)` 二元组；`SkipToEnd` 与读档恢复走全显，普通换页从 0 起。

- [ ] **Step 1: 记录验收基线（无 RED 测试）**

运行并记录当前签名与调用点，供 Step 4 grep 对照：
```bash
grep -n 'mStage(\|VnView::VnView\|renderBody\|renderBackground' source/vnview.cpp
```
Expected: 输出现有 5 处左右；新构造尚未出现 `play_voice` 尾参。

- [ ] **Step 2: 实现 VnView 构造链与逐字状态**

1. `vnview.h`：新增私有成员 `presentation::Typewriter mTypewriter;`、`std::string mLastNodeId;`、`std::size_t mLastPage = 0;`、`bool mForceRevealAll = false;`；新增 `void revealAllText();` 与私有 `void renderCharacters();`、`void renderCg();`。
2. `vnview.cpp`：把现有 9 参构造扩为 11 参（追加两个尾参），在 `mStage(...)` 初始化列表末尾转交 `play_voice, voice_context`；旧 9 参与 4 参构造继续委托，尾参为 `nullptr`（用默认实参即可，不必再写重载）。

- [ ] **Step 3: 实现 update 逐字顺序与绘制**

1. `update()`：按 Interfaces 的固定顺序改。`ms = max(0, int(dt*1000))`；`scaled = mPace.scaledDeltaMs(ms)`；先 `stage.advanceTime(scaled)`，再处理终态 / Cancel(`SkipToEnd`，同时置 `mForceRevealAll=true`) / NeedChoice 分支，然后做 `(node_id,page)` 变化检测并 `configure(PageCharCount(...))`，最后在 NeedAdvance 且未 `completed()` 时 `advance(scaled)` + `stage.revealChars(global)`。
2. A 键语义：NeedAdvance 下若 `!mTypewriter.completed()` → 调 `revealAllText()` 且不翻页；已全显 → `StageInput::Advance`。`revealAllText()` 内部只用 `revealAll()` + `revealChars(PageCharOffset + revealed)`，**禁止**调 `onInstantReveal(false)`。
3. 自动翻页：只在 `mTypewriter.completed()` 为真时调 `mPace.shouldAutoAdvance(ms)`（原始 ms）。
4. `renderBody()`：用 `VisiblePrefix(mStage.displayLines(), PageCharOffset(...) + mTypewriter.revealed())` 取子串，只画 `mStage.page()` 起 `mStage.pageSize()` 行。
5. `renderCharacters()`：把 `presentation().characters` 拷进 `std::map<std::string, CharacterSpec>`（按 slot 字典序），assetId 取 `appearance_id` 非空者优先否则 `actor_id`；经 `mResolveAsset` 解析后用共享 `loadTexture` 缓存与 `mFailedAssets` 负缓存；高度 720 等比缩放、水平居中、底部对齐；`dimmed` 设 `SDL_SetTextureAlphaMod(128)`（绘制后恢复 255）。
6. `renderCg()`：`cg_asset_id` 非空时全屏铺满，复用同一缓存；在背景之后、立绘之前调用。
7. `render()` 顺序：背景 → CG → 立绘 → 正文 → 选项 → HUD；HUD 提示追加 `X:存档`。
8. 页变化检测里若 `mForceRevealAll` 为 true 则 `revealAll()` 并清标志（覆盖 SkipToEnd 与读档恢复）。

- [ ] **Step 4: 验证 GREEN**

重跑 build/run（host 全绿）并做签名验收：
```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && ./tests/build/core_tests.exe | tail -n 3
grep -n 'play_voice\|revealAllText\|renderCharacters\|renderCg' source/vnview.h source/vnview.cpp
grep -c 'onInstantReveal' source/vnview.cpp
```
Expected: host 全绿（206，无 `[FAIL]`）；grep 显示构造链转交 `play_voice` 且 `revealAllText` / `renderCharacters` / `renderCg` 均存在；`onInstantReveal` 计数为 **0**（VnView 不得直接用它）。

- [ ] **Step 5: Commit**

```bash
git add source/vnview.h source/vnview.cpp
git commit -m "feat: render typewriter characters and CG with voice forwarding"
```

---

### Task 6: main 接线、存档子循环与文档落地

**Files:**
- Modify: `source/main.cpp`
- Modify: `docs/galgame-authoring-guide.md`（§4.1 图片、§4.3 音频、§12.4 未实现项）
- Modify: `examples/sample_gamepack/manifest.json`、`examples/sample_gamepack/README.md`
- Test: 无新增 host 用例（main 需真实平台后端）；全量回归 + Switch 三次构建。

**Interfaces:**
- Consumes: Task 2 的 `kInputSave` / `AudioSink::playVoice`；Task 3 的 `PlayVoiceFn`；Task 4 的 `Shell::enterSaveGame` / `notifySaveDone` / `notifySaveFailed` / `ShellActionKind::SaveGame`；Task 5 的 `VnView` 11 参构造与 `revealAllText()`；既有 `CommitSlotSave`（`core/manager.h:102`）。
- Produces: `runGame()` 追加 `shell::Shell &shell, ShellViewRenderer &shell_renderer` 两个入参（调用点只有 `main.cpp:540` 一处）。

- [ ] **Step 1: 写语音回调并接进 VnView**

在 `main.cpp` 仿 `playSeCallback` 增 `playVoiceCallback(const std::string&, bool, void*)`：取 `resolveAssetPath` 后调 `ctx->backend->audio()->playVoice(path, interrupt)`，audio 为 nullptr 时静默返回。把 `VnView` 构造改为 11 参，尾参传 `playVoiceCallback, &audio_ctx`。

- [ ] **Step 2: 改 runGame 签名并加保存子循环**

1. `runGame` 形参末尾追加 `shell::Shell &shell, ShellViewRenderer &shell_renderer`；`main.cpp:540` 调用点传入二者（`shell_renderer` 在 runGame 调用前已构造）。
2. 在游戏 `while (backend.running())` 内、`kInputPlus` 判断之后、原始 `ms` / `dt` 计算之后，插入 `if (down & kInputSave)` 分支：
   - `shell.enterSaveGame()`；
   - 内层 `while (backend.running())` 每帧：重新 `pollInput()`、`now_ticks=backend.nowMs()`、`last_ticks=now_ticks`（**必须**，防 dt 累积）、按既有优先级把 down 映射为 `ShellInput`、`shell.handle(input)`、`shell_renderer.render(shell.view())`、`backend.present()`；
   - 收到 `SaveGame{slot}` → `CommitSlotSave(game_backend, slot, stage.session())`；成功则 `shell.notifySaveDone()` 并重新查 3 个 `Exists("slot_"+i)` 调 `shell.setSlotOccupancy(...)`（复用 `bindPack` 的既有逻辑形状）→ break；失败则 `shell.notifySaveFailed("存档写入失败")` → 继续内层循环；
   - 收到 Cancel → 回游戏（Shell 在 SaveGame 的 Cancel 已切 Game）→ break；
   - 保存期间**不**调 `view.update()`、**不**调 `mPace.observeInput()`、**不**调 `stopBgm()`（BGM 持续），返回游戏后**不**调 `syncBgmSnapshot`。
3. 在恢复路径 `onAfterRestore()` 成功后、`ready=true` 之前调 `view.revealAllText()`（读档后全显）。

- [ ] **Step 3: 更新作者指南与样例包**

1. `docs/galgame-authoring-guide.md` §4.1：补「立绘/CG assetId 必须注册到 `manifest.assets`，框架不按目录猜路径；立绘取 `appearanceId`（空则 `actorId`），CG 取 `cg_asset_id`」。
2. §4.3：补「语音只支持 WAV；`voice.assetId` 必须注册到 `manifest.assets`；复用 SE 音量；非 WAV 加载失败静默跳过并记录日志」；删掉/改写已过时的「播放侧没接」段。
3. §12.4 未实现项：把逐字 / 立绘 / CG / 语音从「未实现」移到已实现，保留 video / 淡入 / 桌面 Web 归 M7。
4. `examples/sample_gamepack/manifest.json`：`assets` 增加 `char_sample` / `cg_sample` / `voice_sample` 三条，复用包内已有资源路径作占位（`gfx/bg/sample_bg.png`、`audio/se_click.wav`），并在 `README.md` 注明「占位注册仅演示格式，真实包需替换为实际立绘 / CG / 语音资源」——避免引入加载失败。

- [ ] **Step 4: 全量验证**

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && ./tests/build/core_tests.exe | tail -n 3
grep -n 'sdmc:\|SDL2/\|switch.h' source/main.cpp
```
Expected: host `206` 个测试、0 失败；`grep` 无输出（main 仍零平台字面/头）。

```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make" > /tmp/m6_switch_build.log 2>&1; code=$?; tail -n 10 /tmp/m6_switch_build.log; echo "SWITCH_EXIT=$code"; git status --short romfs
```
Expected: `SWITCH_EXIT=0`（默认 / 样例包 / 默认三次构建全部成功）；`romfs/` 仍仅 `.gitkeep`（样例包构建用的是临时 ROMFS 目录，不得污染仓库 `romfs/`）。此命令与 M4/M5 收尾验收完全一致。

- [ ] **Step 5: Commit**

```bash
git add source/main.cpp docs/galgame-authoring-guide.md examples/sample_gamepack/manifest.json examples/sample_gamepack/README.md
git commit -m "feat: wire in-game save, voice and restored reveal in main"
```

---

## Self-Review（写完计划后对照 spec 检查）

- **Spec coverage**：目标 1（存档）→ Task 2/4/6；目标 2（逐字 + `at_char` + 全显后计时）→ Task 1/5；目标 3（立绘/CG）→ Task 5/6（资源约定）；目标 4（语音 + 打断 + 读档静默）→ Task 2/3/5/6；平台边界 → 每个任务的 Global Constraints；验证计划 → 各任务 Step 4 与 Task 6 Step 4。无遗漏目标。
- **Step scan**：每个测试步骤都给了用例名 + 具体断言；每个实现步骤给了签名/文件/固定值；验证步骤给了命令 + 期望输出。无「处理边界」类空泛行。
- **Type consistency**：`PlayVoiceFn` 在 Task 3 定义、Task 5/6 按同名同签名使用；`Typewriter` 三个纯函数在 Task 1 定义、Task 5 按同名使用；`kInputSave` / `ShellActionKind::SaveGame` / `enterSaveGame` / `notifySaveDone` / `notifySaveFailed` 在 Task 2/4 定义、Task 6 按同名使用；`revealAllText` 在 Task 5 定义、Task 6 调用。无拼写漂移。
- **Review Focus**：五类风险分别由 Task 1（两条）、Task 2（Switch 代码审）、Task 6（代码审 + 作者指南）钉住；SE 抢通道与菜单 dt 两类无 host 测已在文中明确说明原因与替代验证手段。
- **Proportion**：计划比 spec 略长，但增量集中在测试用例的具体断言与命令配方；实现步骤只给签名和固定的算法值，未抄写代码体。
