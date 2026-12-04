# M3 演出闭环 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让平台无关的 `Stage` 产出可单测的演出快照（背景/CG/角色/BGM/一次性事件）、BGM 与 at_char 回调链路、以及不补播历史音效的 `onAfterRestore`，并让 VnView 用快照绘制静态背景。

**Architecture:** 在 `stage.h` 内累积 `StagePresentation` 快照——持续状态"声明即更新、未声明即保持"，一次性事件随节点重置；SE/BGM 播放走回调注入。`onAfterRestore` 从图入口沿 `history` 纯数据重演 content 重建持续状态，全程静默。VnView 通过资源解析回调按需加载并缓存背景纹理，不改 core 与契约。

**Tech Stack:** C++11、`-fno-exceptions -fno-rtti`、`nlohmann/json` header-only、SDL2/SDL_image/SDL_mixer（仅平台侧）、devkitPro Switch 工具链、极简 host 测试框架（`test_harness.h`）。

**Spec:** `docs/superpowers/specs/2026-12-04-m3-presentation-loop-design.md`

## Global Constraints

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` 错误码 + 输出参数，不用异常。
- `source/core/` 不 include 平台头、不解析 content，只透传 `content_raw`。
- `source/presentation/` 不得 include `assets.h`、`switch.h`、SDL 或 libnx 头。
- 容器用 `std::map` / `std::set` 保证确定性遍历。
- 新增单测由 `tests/test_main.cpp` 直接 `#include`，不改 `tests/CMakeLists.txt`、不加 target。
- 不改 v3.1 契约；不碰迁移器 `H:/code/rea/smjre/`、不碰真实游戏包 `F:/ai/game_dev-gamepack/`。
- 不改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`。
- 不碰 `romfs/`、不新增样例素材、不改 `examples/sample_gamepack/`。
- 音频真实出声归 M5；M3  SE/BGM 回调均为日志（假回调），只验证调度。
- 不做逐字打字机、不渲染角色/video、不做背景淡入；voice 只进快照不验证播放。
- Switch 构建唯一入口：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make ..."`。
- 剧本或 RomFS 变化后必须 `make clean && make`；构建后 `git status --short romfs` 必须为空。
- host 测试命令需在每 shell 显式导出环境变量（vcvars 不继承）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

基线：host 140 个用例、0 失败。

## Review Focus

- 恢复到一个"未声明 scene/bgm"的节点：快照必须是沿途累积值，不是清零 → Task 2 `stage_restore_rebuilds_accumulated_snapshot`。
- 恢复瞬间不能补播历史延迟音效：SE 与 BGM 播放回调都必须零调用 → Task 2 `stage_restore_is_silent`。
- 未知 BGM `policy`：保持现状、不报错、不写进校验器 → Task 1 `stage_snapshot_unknown_policy_is_noop`。
- 一次性事件（titleCard/voice）不能跨节点残留 → Task 1 `stage_snapshot_one_shot_events_reset_per_node`。
- 背景资源缺失：VnView 跳过绘制、不崩溃、不阻断正文 → Task 3 `renderBackground` 的审查点（host 不编译 VnView，靠 Switch 样例构建 + 代码审查）。
- Stage 持有 `Graph` 裸指针：Task 3 改 `main.cpp` 时 `Graph graph;` 必须继续先于 `VnView view;` 声明。

---

### Task 1: 演出快照结构与持续状态累积

**Files:**
- Modify: `source/presentation/stage.h`（新增 `StagePresentation`、`Stage::presentation()`、private 累积逻辑）
- Test: `tests/test_stage.cpp`（追加 5 个用例 + 一个多节点 helper）

**Interfaces:**
- Consumes: `presentation::ContentView` / `SceneView` / `BgmSpec` / `VoiceSpec` / `TitleCardSpec` / `VideoSpec` / `ScreenEffectSpec` / `CharacterSpec`（`content.h`，均已存在）；`Stage::applyStep` 现有解析路径。
- Produces:
  - `struct StagePresentation`（`stage.h`，字段逐字如下）：
    ```cpp
    struct StagePresentation {
        std::string background_asset_id;   // 空 = 无背景
        std::string cg_asset_id;           // 空 = 无 CG
        std::vector<CharacterSpec> characters;
        bool bgm_active;                   // 默认 false
        std::string bgm_asset_id;
        int bgm_fade_ms;                   // 默认 0
        bool bgm_loop;                     // 默认 true
        TitleCardSpec title_card;          // 当前节点一次性
        VideoSpec video;                   // 当前节点一次性
        VoiceSpec voice;                   // 当前节点一次性
        std::vector<ScreenEffectSpec> screen_effects; // 当前节点一次性
        std::string node_id;
        StagePresentation()
            : bgm_active(false), bgm_fade_ms(0), bgm_loop(true) {}
    };
    ```
  - `const StagePresentation &presentation() const`（`Stage` 公开访问器）。
  - 内部累积规则（Task 2/3 依赖其行为，不依赖其函数名）：持续字段"声明即更新、未声明即保持"；一次性字段每个新节点先清空再按本节点 content 填充；角色按 `slot` 覆盖/追加且保持既有顺序。

- [ ] **Step 1: 追加测试 helper 与 5 个失败用例**

在 `tests/test_stage.cpp` 匿名 namespace 内追加：
```cpp
// 构造链式图 S_01 -> S_02 -> ... -> S_END；每条边 mode=choice，
// 使每个 presentation 节点挂起 NeedChoice，可用 handle(Advance) 逐个推进。
// contents[i] 是第 i 个 presentation 节点的 content JSON 对象文本。
Graph MakeChoiceChain(const std::vector<std::string> &contents);
```
helper 图规则：`entry_node_id=S_01`；节点 id 依次 `S_01`、`S_02`…；末节点 `S_END`（kind=terminal, ending_id=`END_CHAIN`）；每个 presentation 节点 `fallback_target_id=S_END`；边 `e_1..e_N` 为 choice 边，label 递增；`LoadGraph(doc.dump(), graph)` 必须返回 `Status::Ok`（helper 内 `CHECK`）。

追加 5 个用例（断言列全）：
- `stage_snapshot_background_sticky_and_switch`：`contents = [{scene:{background:{assetId:"bg_A"}},dialogue:{text:"a"}}, {dialogue:{text:"b"}}, {scene:{background:{assetId:"bg_B"}},dialogue:{text:"c"}}]`。load 后断言 `presentation().background_asset_id=="bg_A"`；两次 `handle(StageInput::Advance)` 后依次断言 `"bg_A"`（sticky）、`"bg_B"`（切换）。
- `stage_snapshot_cg_and_characters_merge`：节点 1 `scene.cg.assetId="cg_A"` + `characters=[{slot:"A",actorId:"x"}]`；节点 2 `characters=[{slot:"B",actorId:"y"}]`，无 cg。推进到节点 2 后断言 `cg_asset_id=="cg_A"`、`characters.size()==2`、`characters[0].slot=="A"`、`characters[1].slot=="B"`。
- `stage_snapshot_bgm_policy_play_continue_stop`：节点 1 bgm `policy="play",assetId="bgm_A",fadeMs=500,loop=true`；节点 2 `policy="continue"`（可不带 assetId）；节点 3 `policy="stop"`。断言依次为 `bgm_active==true && bgm_asset_id=="bgm_A" && bgm_fade_ms==500 && bgm_loop==true` → 节点 2 全部保持 → 节点 3 `bgm_active==false`。
- `stage_snapshot_unknown_policy_is_noop`：第一节点 bgm `policy="play",assetId="bgm_A"`，第二节点 `policy="mystery",assetId="bgm_B"`。推进后断言 `bgm_active==true && bgm_asset_id=="bgm_A"`（未知值保持），且 `stage.error().empty()`。
- `stage_snapshot_one_shot_events_reset_per_node`：节点 1 带 `media.titleCard={text:"T1",durationMs:800}` 与 `audio.voice={assetId:"v1",actorId:"a1"}`；节点 2 无这两块。断言节点 1 `title_card.present && title_card.text=="T1" && voice.present && voice.asset_id=="v1"`；推进后断言 `!title_card.present && !voice.present`。

所有用例的 `Stage` 用现有 5 参数构造 `Stage(StageLayout{100,14,5}, FixedMeasure, nullptr, RecordPlay, &plays)`（本任务不改构造签名）。

- [ ] **Step 2: 运行测试确认 RED**

Run: host 命令（见 Global Constraints）
Expected: 编译失败——`StagePresentation` / `presentation()` 未定义。

- [ ] **Step 3: 在 `stage.h` 实现快照与累积**

新增 `StagePresentation`（字段逐字照 Interfaces）、`Stage::presentation()`；在 `Stage` 内新增成员 `StagePresentation mPresentation` 与 private 方法 `void accumulateSnapshot(const ContentView &content)`。

`accumulateSnapshot` 规则（按字段）：
- `content.scene.background.present` → 更新 `background_asset_id`（含空串清屏）；`transition` 不写入快照。
- `content.scene.cg_present` → 更新 `cg_asset_id`。
- `content.scene.characters` 非空 → 按 `slot` 覆盖同槽字段、新槽追加到末尾；空列表不清空。
- `content.audio.bgm.present` 且 `policy=="play"` → active=true 并更新 asset/fade/loop；`policy=="stop"` → active=false；其他值（含 `"continue"`、未知、未声明）保持。
- 一次性字段：每次调用先把 `title_card` / `video` / `voice` 置为默认构造、`screen_effects.clear()`，再按 `content.media` / `content.audio.voice` / `content.scene.screen_effects` 的 present 状态填充。
- `node_id` 始终写当前 `mStep.node_id`。

`load` 里重置 `mPresentation = StagePresentation()`；`applyStep` 在 `parseContent` 成功后调用 `accumulateSnapshot(mContent)`（位置：`mCues.configure` 之前均可）。**本任务不改 cue 触发与回调行为**。

- [ ] **Step 4: 运行测试确认 GREEN**

Run: host 命令
Expected: 145 个用例、0 失败（140 + 5）。

- [ ] **Step 5: 提交**

```bash
git add source/presentation/stage.h tests/test_stage.cpp
git commit -m "feat: add accumulated presentation snapshot to Stage"
```

---

### Task 2: BGM 回调、at_char 入口与 onAfterRestore

**Files:**
- Modify: `source/presentation/cue.h`（静默全标记方法）
- Modify: `source/presentation/stage.h`（构造扩展、`PlayBgmFn`、`revealChars`、`onAfterRestore`、`session()`、重演逻辑）
- Test: `tests/test_stage.cpp`（追加 5 个用例 + 恢复场景 helper）

**Interfaces:**
- Consumes: Task 1 的 `StagePresentation` / `presentation()` / 累积规则；`core/manager.h` 的 `RewindStore` / `RecordCheckpoint` / `RewindToStep(session, store, target, StepResult&)`；`core/types.h` 的 `HistoryEntry`；`core/graph.h` 的 `Graph::nodes` / `Node::content_raw`。
- Produces:
  - `typedef void (*PlayBgmFn)(const std::string &asset_id, bool play, int fade_ms, bool loop, void *context);`（`stage.h`）。
  - `Stage` 构造扩展为 7 参数，后两个带默认值（保证 Task 1 与既有测试无需改动）：
    ```cpp
    Stage(const StageLayout &layout, MeasureTextFn measure, void *measure_context,
          PlaySeFn play, void *play_context,
          PlayBgmFn play_bgm = nullptr, void *bgm_context = nullptr);
    ```
  - `void Stage::revealChars(std::size_t n)`：转发 `mCues.onCharRevealed(n)`。
  - `bool Stage::onAfterRestore(const StepResult &step)`：见下方规则。
  - `Session &Stage::session()`（非 const，供 restore API 作用）。
  - `void TypewriterCueDispatcher::markAllTriggeredSilently()`（`cue.h`，把所有 cue 标记已触发但不调 `play_`）。

- [ ] **Step 1: 追加 5 个失败用例**

在 `tests/test_stage.cpp` 追加：
```cpp
// BGM 播放记录：play=true 记录 "+"+asset，play=false 记录 "-"+asset
struct BgmRecord { std::vector<std::string> events; };
void RecordBgm(const std::string &asset, bool play, int, bool, void *ctx);
```

用例：
- `stage_bgm_callback_fires_on_play_and_stop`：用 `MakeChoiceChain` 的四节点图（bgm policy 依次 play(bgm_A)/stop/continue/play(bgm_B)）；构造时传 `RecordBgm, &bgm`。断言 load 后 `bgm.events == {"+bgm_A"}`；推进到 stop 节点后 `{"+bgm_A","-"}`；推进到 continue 节点后 events 不变（静默保持）；再推进到第二个 play 节点后末尾追加 `"+bgm_B"`。未知 policy 不追加事件由 Task 1 的 `stage_snapshot_unknown_policy_is_noop` 覆盖快照保持，本用例补 BGM 回调侧的不触发。
- `stage_reveal_chars_triggers_at_char`：content 带 at_char cue（`charIndex:3`, `onSkipPolicy:"play_all"`）。load 后 `plays.ids` 仅 immediate 一条；`stage.revealChars(2)` 后仍一条；`stage.revealChars(3)` 后新增 at_char 记录；再次 `revealChars(5)` 不重复触发。
- `stage_restore_rebuilds_accumulated_snapshot`：构造 `MakeChoiceChain({"bg_A+dialogue", "no-bg", "bg_B"})`，load 后推进到第三节点（快照 `bg_B`）。构造 `RewindStore`（`tests/test_manager.cpp:790-805` 的 `store` / `state` 写法照抄），在推进过程中为每个节点的 `state` 调用 `RecordCheckpoint(store, state.history.size(), state)`——步号必须等于已消费边数，否则返回 `InvalidSessionState`。再 `RewindToStep(stage.session(), store, 1, step)`（目标步号 1 = 第二节点已消费 1 条边），随后 `CHECK(stage.onAfterRestore(step))`。断言 `presentation().background_asset_id=="bg_A"`（沿途累积值，非第三节点的 bg_B），`stage.kind()==StepResult::Kind::NeedChoice`，`stage.nodeId()` 为第二节点 id。
- `stage_restore_is_silent`：同一恢复场景，`PlayRecord plays` 与 `BgmRecord bgm` 在恢复前记录次数；`onAfterRestore` 后断言两者事件数量不变；带 after_ms / at_char cue 的图上断言 cue dispatcher 已全标记（`revealChars(999)` 与 `advanceTime(10000)` 都不新增播放事件）。
- `stage_restore_then_new_cue_can_fire`：恢复后先 `handle(StageInput::Advance)` 推进到下一个带 immediate SE 的节点，断言新的播放事件确实出现（证明"静默"只作用于恢复瞬间，不破坏后续调度）。

- [ ] **Step 2: 运行测试确认 RED**

Run: host 命令
Expected: 编译失败——`PlayBgmFn` / `revealChars` / `onAfterRestore` / `session()` / `markAllTriggeredSilently()` 未定义。若 Step 1 因接口缺失无法编译，记录为 RED 证据；不得为制造 RED 删除已实现代码。

- [ ] **Step 3: 实现 `cue.h` 静默标记**

新增 public `void markAllTriggeredSilently()`，内部复用 `markAllTriggered()`，不调用 `play_`。不改 `onInstantReveal` 既有语义。

- [ ] **Step 4: 实现 `stage.h` 构造扩展、BGM 回调与 `revealChars`**

按 Interfaces 的签名扩展构造函数，新增成员 `PlayBgmFn mPlayBgm` / `void *mBgmContext` 并初始化。`applyStep` 中解析 BGM 后：仅当 `policy=="play"` 或 `"stop"` 时调 `mPlayBgm`（非空才调），传 `asset_id` / `play` / `fade_ms` / `loop` / context；`continue`/未知/未声明不调。此调用只在 `applyStep`（正常推进）发生，`onAfterRestore` 路径不得触发。新增 `revealChars` 转发。

- [ ] **Step 5: 实现 `onAfterRestore` 与重演**

新增 private 方法（签名由实施者定，行为如下）：
```
StagePresentation replaySnapshot(const Graph &graph,
                                 const std::vector<HistoryEntry> &history);
```
从 `graph.nodes[graph.entry_node_id].content_raw` 开始 `parseContent` + `accumulateSnapshot`；再按 `history` 顺序对每个 `to_node_id` 取 `graph.nodes[...]` 的 `content_raw` 同样累积（router/terminal 节点 content 为空则自然无更新）。返回累积结果。

`onAfterRestore(const StepResult &step)` 行为：
- `step.kind==Error` → 写 `mError`、返回 false（与 `load` 的错误路径一致），对象仍可用。
- 其余：`mStep = step`；`mContent = parseContent(step.content_raw)`；`mPresentation = replaySnapshot(*mSession.graph, step.final_state.history)`；随后用 `mContent` 再调一次 `accumulateSnapshot`（只覆盖一次性事件与 node_id，持续字段因本节点未声明而保持）；重建 `mDisplay` / `mPage=0` / `mChoiceIndex=0` / `mPageSize`（同 `applyStep` 的规则）；`mFinished=false`、`mError.clear()`。
- **不重置 `mSession`、不推进核心、不调用任何播放回调**；`mCues.configure(mContent.audio.se_list, mPlay, mPlayContext)` 后调 `markAllTriggeredSilently()`。
- 返回 true。

`session()` 返回 `mSession` 非 const 引用。

- [ ] **Step 6: 运行测试确认 GREEN**

Run: host 命令
Expected: 150 个用例、0 失败（145 + 5）。

- [ ] **Step 7: 提交**

```bash
git add source/presentation/cue.h source/presentation/stage.h tests/test_stage.cpp
git commit -m "feat: add BGM callback, at_char entry and silent restore"
```

---

### Task 3: VnView 背景适配、main 接线与文档

**Files:**
- Modify: `source/vnview.h`（构造签名、资源解析回调类型、纹理缓存成员、`renderBackground`）
- Modify: `source/vnview.cpp`（BGM 日志回调、构造注入、背景加载/绘制/释放）
- Modify: `source/main.cpp`（构造资源解析回调上下文并注入 VnView）
- Modify: `docs/galgame-authoring-guide.md`（新增 M3 边界一节）
- Test: 无新增 host 用例；靠 Switch 默认构建与样例包构建验证。

**Interfaces:**
- Consumes: Task 1 的 `Stage::presentation()`；Task 2 的 `PlayBgmFn`；`manifest/manifest.h` 的 `ResolveAsset(const Manifest&, const std::string&, std::string&)` 与 `JoinPath(const std::string&, const std::string&)`（两者都在该头）；`assets.h` 的 `loadTexture` / `drawText`。
- Produces:
  - `typedef std::string (*ResolveAssetPathFn)(const std::string &asset_id, void *context);`（`vnview.h`）。
  - `VnView(SDL_Renderer *ren, TTF_Font *font, ResolveAssetPathFn resolve_asset, void *resolve_context);`（替换原两参数构造；`main.cpp` 是唯一调用方）。
  - `main.cpp` 内一个解析回调，把 `assetId` 经 `ResolveAsset(pack.manifest, ...)` 得到相对路径，再用 `JoinPath(root, rel)` 得到完整路径；上下文结构体持有 `const GamePack&` 与 root 字符串，生命周期覆盖 view。

- [ ] **Step 1: 修改 `vnview.h`**

新增 `ResolveAssetPathFn` typedef；构造签名改为三参数 + context；新增成员 `ResolveAssetPathFn mResolveAsset` / `void *mResolveContext` / `std::map<std::string, SDL_Texture*> mTextures`；新增 private `void renderBackground();`；新增析构 `~VnView()` 释放纹理缓存（不 close font/renderer，仍由 main 管理）。

- [ ] **Step 2: 修改 `vnview.cpp`**

新增 BGM 日志回调 `void playBgm(const std::string&, bool, int, bool, void*)`（打印 `VNView: BGM play/stop <asset>`，遵循假回调边界）。构造函数按新签名初始化三个新成员，并把 `playBgm, nullptr` 作为 Stage 的第 6/7 个参数传入。

`renderBackground()`：取 `mStage.presentation().background_asset_id`，空则直接返回；先查 `mTextures`，未命中则经 `mResolveAsset(asset_id, mResolveContext)` 得路径，非空则 `loadTexture(mRen, path.c_str())`，失败或路径空则记日志并返回（不崩溃）；命中纹理后用 `SDL_RenderCopyEx(mRen, tex, nullptr, nullptr, 0, nullptr, SDL_FLIP_NONE)` 铺满屏幕。

`render()` 在 `SDL_RenderClear` 之后调用 `renderBackground()`，但**错误画面分支优先**：先判 `Error` 走 `renderError(); return;`（保持黑底红字不变），再绘制背景，然后 `renderBody()` / `renderHud()` / 结局 / 选项。`renderBody` 保持用 `mStage.pageSize()` 作为绘制起点，HUD/选项/结局/错误画面逐字不变。

- [ ] **Step 3: 修改 `main.cpp`**

在 `GamePack pack` 加载成功后、`VnView` 构造前，定义解析上下文与回调（照 Interfaces）。保证 `Graph graph;` 仍在 `VnView view;` **之前**声明（M2 的裸指针生命周期契约）。传 `resolveAsset, &ctx` 给 VnView 构造函数。其余主循环与错误画面不变。

- [ ] **Step 4: host 回归**

Run: host 命令
Expected: 150 个用例、0 失败（host 不编译 `vnview.cpp` / `main.cpp`，此步确认无间接回归）。

- [ ] **Step 5: Switch 双重构建验证**

依次执行（顺序不可换，样例构建后必须恢复默认）：
```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make ROMFS=examples/sample_gamepack 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
```
Expected: 三条 EXIT=0；每条后 `git status --short romfs` 为空。样例包构建应把 `gfx/bg/sample_bg.png` 打进 RomFS（构建日志可见）。

- [ ] **Step 6: 更新作者指南**

在 `docs/galgame-authoring-guide.md` 末尾新增一节"演出快照与 M3 边界"，说明：Stage 快照的持续/一次性字段语义、BGM policy 三态、`onAfterRestore` 静默与重演规则；明确未实现项（逐字、角色立绘绘制、video、淡入、真实音频）及各自归属里程碑；说明背景图来自 manifest `assets` 映射的 `assetId`。

- [ ] **Step 7: 提交**

```bash
git add source/vnview.h source/vnview.cpp source/main.cpp docs/galgame-authoring-guide.md
git commit -m "feat: render background from stage snapshot and document M3 boundary"
```
