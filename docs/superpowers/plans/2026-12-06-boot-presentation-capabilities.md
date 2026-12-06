# 启动链演出能力补全实施计划（2026-12-06）

对应设计稿：`docs/superpowers/specs/2026-12-06-boot-presentation-capabilities-design.md`
工作目录：`F:/ai/game_dev`。C++11、`-fno-exceptions -fno-rtti`。

## 全局约束

- 不改 `source/core/` 的表现层字面（grep `flash|fadeMs|screenEffects|stopSeOnEnter|timed.*delay` 必须为空）。
- **测试接线时序（阻断项修正）**：`tests/test_main.cpp` 由 **T1 一次性接线**两个新测试文件（唯一所有者）；T2–T5 只读复用，绝不改动。这样 T1 提交后 `MakeTimedChain` 测试即进入全量编译，避免"T4 验证要求 T5 已接线"的时序倒置。
- `format_version` 保持 1（`source/manifest/manifest.cpp:77`）；存档字段不变（`manager.cpp:551-555`）。
- Stage 构造签名新增 `StopSeFn` 时**必须带默认参数**（`= nullptr` 与 `= nullptr` context），避免改动 `tests/` 中十余处 `Stage(...)` 调用（`test_stage.cpp:182,197`、`test_cursor_se.cpp:174` 等）。
- **VnView 构造签名（Critical）**：`vnview.h:35-41` 的 `play_voice`/`voice_context` 已是带默认值的尾部参数。C++ 规则要求默认参数之后不得再声明无默认值参数，因此新增的 `StopSeFn stop_se`/`void *stop_context` **必须同样带默认值 `= nullptr`**，位置在 `voice_context` 之后。`main.cpp:311` 显式传真实回调；简版构造（`vnview.cpp:85`）与测试委托构造走默认值。
- 每个任务按 TDD：先写/补失败测试 → 确认失败 → 实现 → 全量通过 → 独立审查 → 提交。

### 构建与测试环境（每个 bash 会话都要导出）

```bash
cd /f/ai/game_dev
VC="H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207"
SDK="C:/Program Files (x86)/Windows Kits/10"; SDKV="10.0.26100.0"
export INCLUDE="$VC/include;$SDK/Include/$SDKV/ucrt;$SDK/Include/$SDKV/shared;$SDK/Include/$SDKV/um;$SDK/Include/$SDKV/winrt"
export LIB="$VC/lib/x64;$SDK/Lib/$SDKV/ucrt/x64;$SDK/Lib/$SDKV/um/x64"
export MSYS_NO_PATHCONV=1
cmake --build tests/build -j 4
./tests/build/core_tests.exe
```

Switch 构建唯一可靠入口：
```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"
```

---

## Task 1: core 新节点 `timed`

**Files:**
- Modify: `source/core/graph.cpp`（`IsKnownNodeKind` @86-89）
- Modify: `source/core/types.h`（`StepResult` @119-134 增 `std::string node_kind`）
- Modify: `source/core/machine.cpp`（`MakeSuspend` @398-405 填 node.kind；`VisitCurrentNode` @502-507 让 timed 走 `DecidePresentation`；`ResumeSuspended` @524 接受 timed）
- Modify: `tests/test_main.cpp`（在 `test_cursor_se.cpp` include 之后一次性加两行 include——T1 是唯一接线所有者）
- Test: `tests/test_timed_node.cpp`（新建）、`tests/test_screen_flash.cpp`（由 T2 建内容，本任务先建空占位文件以便接线）

**Interfaces:**
- Produces: `StepResult::node_kind`（默认空串）
- Consumes: `StepUntilSuspendOrEnd`、`MakeChoiceChain` helper（`tests/test_stage.cpp:62`）。**`MakeTimedChain`/`NewSession` 不存在**（已核实），T1 必须在 `tests/test_timed_node.cpp` 自建：仿 `MakeChoiceChain` 构图，把首节点 `kind` 设为 `"timed"`、出边为 auto 到 `S_END`；session 用 `StepUntilSuspendOrEnd` 所需的最小 Session 初始化（参照 `tests/test_stage.cpp` 中 `MakeChoiceChain` 用例的 session 构造）

**Goal:** timed 节点在 core 层挂起为 NeedAdvance（无 selectable 时），不静默跨越，`node_kind=="timed"` 随 StepResult 透传。

- [ ] **Step 1: 写失败测试**（`tests/test_timed_node.cpp`）

自建图：`S_TIMED`（kind=`timed`，单条 auto 边到 `S_END` terminal）。参照 `MakeChoiceChain` 的构图 helper 写法，但把首节点 kind 改为 `"timed"`。用例：

```cpp
TEST(timed_node_suspends_as_need_advance_with_kind) {
    Graph graph = MakeTimedChain();  // S_TIMED --auto--> S_END
    Session session = NewSession(graph);
    StepResult step = StepUntilSuspendOrEnd(session);
    CHECK(step.kind == StepResult::Kind::NeedAdvance);
    CHECK(step.node_id == "S_TIMED");
    CHECK(step.node_kind == "timed");   // 实现前编译失败/断言失败
}
```

再补：`timed_node_not_silently_skipped`（断言 `session.silent_steps` 未因 timed 增加而跨越）；`timed_node_with_selectable_returns_need_choice`（有 selectable 边时 kind=NeedChoice 且 node_kind 仍为 timed，验证运行时降级）；`make_suspend_default_node_kind_empty`（其他节点构造的 StepResult node_kind 为空，兼容旧路径）。

**T3 追加的 Stage 级用例还需覆盖**：`stage_auto_delay_non_positive_returns_minus_one`（`autoDelayMs` 缺省或 ≤0 时 `autoAdvanceDelayMs()` 返回 -1，对应设计稿不变量 2 的降级行为；日志节流为可选断言，若实现诊断则验证只输出一次）。

- [ ] **Step 2: 接线并确认失败**

在 `tests/test_main.cpp` 的 `#include "test_cursor_se.cpp"` 之后一次性加入：
```cpp
#include "test_timed_node.cpp"
#include "test_screen_flash.cpp"
```
（`test_screen_flash.cpp` 本任务先建空文件占位，T2 填内容）。构建运行，确认 timed 用例失败（编译失败亦可，说明字段缺失）。**此后 T2–T5 只读复用此接线，不得改动 test_main.cpp。**

- [ ] **Step 3: 实现 core**

1. `graph.cpp:86-89`：`IsKnownNodeKind` 增加 `|| kind == "timed"`。
2. `types.h:119-134`：`StepResult` 增 `std::string node_kind;`（构造可不显式初始化，string 默认空串）。
3. `machine.cpp:398-405`：`MakeSuspend` 中 `result.node_kind = node.kind;`。
4. `machine.cpp:502-507`：`if (node->kind == "router" || node->kind == "action")` 保持不变；新增 `if (node->kind == "timed") { session.silent_steps = 0; return DecidePresentation(...); }`（与 presentation 同路径）。
5. `machine.cpp:524`：`ResumeSuspended` 的 `if (node->kind != "presentation")` 改为 `!= "presentation" && != "timed"`。
6. **不改 validator**（kind 合法性由 `graph.cpp:421` 加载期拦截；selectable 是运行时 guard 求值，静态不可判）。

- [ ] **Step 4: 验证并提交**

全量 host 测试（T1 已完成接线，此处应含新 timed 用例）；grep `source/core/` 确认无表现层字面。提交：
```
git add source/core/graph.cpp source/core/types.h source/core/machine.cpp tests/test_timed_node.cpp tests/test_screen_flash.cpp tests/test_main.cpp
git commit -m "feat(core): add timed node kind with node_kind passthrough"
```

---

## Task 2: 解析、视图与纯函数

**Files:**
- Modify: `source/presentation/content.h`（`TransitionSpec` @21-25、`MenuMapView` @146-153、`SceneView` @48-60、`parseTransition`、`parseMenuMap`、`parseScene` @275-288）
- Create: `source/presentation/screen_flash.h`（header-only，无 SDL/libnx）
- Test: `tests/test_screen_flash.cpp`（新建，只写内容不接线）

**Interfaces:**
- Produces: `TransitionSpec.color`、`MenuMapView.fade_ms`、`SceneView.stop_se_on_enter`；`screen_flash.h::{ParseColor, FlashAlpha, ShouldRenderFlash}`
- Consumes: `detail::str/integer/boolean`、`background_fade.h::BackgroundFade::alpha()`（F3 复用）

**Goal:** 三个新字段解析容错正确；颜色与 alpha 纯函数 host 可测。

- [ ] **Step 1: 写失败测试**（`tests/test_screen_flash.cpp`）

用例：
- `parse_color_hash_rgb`（`#FFFFFF` → `{255,255,255}`）
- `parse_color_rgb_fn`（`rgb(1,2,3)` → `{1,2,3}`）
- `parse_color_invalid_falls_back`（非法串 → 指定 fallback，如白）
- `flash_alpha_linear`（0→0、半程→127±1、结束→255）
- `should_render_flash_unknown_type_false`（未知 type 不渲染、不 Fatal）
- `parse_transition_color_field`（`transition.color` 解析进 `TransitionSpec.color`，缺省空串）
- `parse_menu_map_fade_ms`（`menuMap.fadeMs` 解析，负数/非数字→0）
- `parse_scene_stop_se_on_enter`（`scene.stopSeOnEnter` 布尔解析，缺省 false）

- [ ] **Step 2: 确认失败**（符号缺失即红；接线已在 T1 完成，T2 只填 `test_screen_flash.cpp` 内容）

- [ ] **Step 3: 实现**

1. `screen_flash.h`：
```cpp
struct RgbColor { int r, g, b; };
inline bool ParseColor(const std::string &s, RgbColor &out);  // 支持 #RRGGBB / rgb(r,g,b)，非法返回 false
inline int FlashAlpha(int elapsed_ms, int duration_ms);      // 线性 0..255，duration<=0 视为 255
inline bool ShouldRenderFlash(const std::string &type);      // 仅 "flash" 为 true
```
纯函数不 include SDL/libnx；颜色分量钳到 [0,255]。
2. `content.h`：`TransitionSpec` 增 `std::string color;`；`parseTransition` 用 `detail::str(*p, "color")`。`MenuMapView` 增 `int fade_ms = 0;`；`parseMenuMap` 用 `detail::integer(*menu, "fadeMs", 0)` 并钳 `<0→0`。`SceneView` 增 `bool stop_se_on_enter = false;`；`parseScene` 用 `detail::boolean(*scene, "stopSeOnEnter", false)`。
3. F3 alpha 复用 `BackgroundFade::alpha()`，不在本任务新增 alpha 纯函数。

- [ ] **Step 4: 验证并提交**

```
git add source/presentation/content.h source/presentation/screen_flash.h tests/test_screen_flash.cpp
git commit -m "feat(presentation): parse transition color, map fade and stopSe fields"
```

---

## Task 3: Stage 接线（含 StopSeFn 注入）

**Files:**
- Modify: `source/presentation/cue.h`（新增 `typedef void (*StopSeFn)(void *);`）
- Modify: `source/presentation/stage.h`（构造签名、`autoAdvanceDelayMs()`、`timedRestoreSuppressed()`、`mTimedRestoreSuppressed`、节点进入时 StopSe 调用、`onAfterRestore` 置抑制）
- Modify: `source/vnview.h` / `source/vnview.cpp`（构造签名新增 `StopSeFn` 实参并传给 Stage）
- Modify: `source/platform/platform_backend.h`（`AudioSink` 新增 `stopAllSe()` 纯虚）
- Modify: `source/platform/switch_backend.cpp`（`SwitchAudioSink::stopAllSe()` 实现 `Mix_HaltChannel(-1)`）
- Modify: `tests/test_switch_backend_contract.cpp`（`VoiceProbe` 补 `stopAllSe()` 实现）
- Modify: `source/main.cpp:247-315`（新增 stopSe 回调取 `backend.audio()->stopAllSe()`；`:311` VnView 构造加实参）
- Test: `tests/test_timed_node.cpp`（追加 Stage 级用例，T1 已建文件）

**Interfaces:**
- Produces: `Stage::autoAdvanceDelayMs()`、`Stage::timedRestoreSuppressed()`（Stage 级，T3 实现并可断言）
- **不变量 5 的状态查询（`VnView::flashQueueSize()`/`mapFadeActive()`）属 T4**：它们是 VnView 成员，T3 不得加桩（假绿且掩盖 T4 遗漏）。T3 的恢复静默只断言 Stage 层 `timedRestoreSuppressed()` 与 StopSe 计数；flash/mapFade 的恢复断言在 T4 测试补。
- Consumes: `StopSeFn`、`SceneView.stop_se_on_enter`、`StepResult.node_kind`、`DialogueView.auto_delay_ms`

**Goal:** Stage 能回答 timed 自动推进查询、恢复抑制可断言、节点进入时停 SE、恢复静默。

- [ ] **Step 1: 写失败测试**（追加到 `tests/test_timed_node.cpp`）

用例：
- `stage_auto_delay_returns_value_for_timed`（Stage 加载 timed 图，`autoAdvanceDelayMs()==500`）
- `stage_auto_delay_returns_minus_one_for_presentation`（普通 presentation 返回 -1）
- `stage_auto_delay_non_positive_returns_minus_one`（timed 节点但 `autoDelayMs` 缺省或 ≤0 时返回 -1，对应设计稿不变量 2 的降级行为；若实现诊断日志则断言节流只输出一次）
- `stage_restore_suppresses_timed_auto`（走 attach → LoadSlotSave → StepUntilSuspendOrEnd → onAfterRestore，`timedRestoreSuppressed()==true` 且 `autoAdvanceDelayMs()==-1`；复用 `test_line_cursor_restore.cpp` 的存档 helper 风格，但图要自建 timed 图）
- `stage_restore_suppression_released_after_advance`（不变量 3 的解除侧：恢复后逐页 `Advance` 到末页，再提交一次 `Advance` 推进核心到下一节点，`timedRestoreSuppressed()==false`；若下一节点也是 timed 且声明 `autoDelayMs>0`，`autoAdvanceDelayMs()` 恢复正值）
- `stage_stop_se_on_enter_calls_once`（Stage 构造注入记录型 StopSeFn，加载带 `scene.stopSeOnEnter:true` 图并进入节点，回调计数 1）
- `stage_stop_se_not_called_on_restore`（恢复路径零调用）

- [ ] **Step 2: 确认失败**

- [ ] **Step 3: 实现**

1. `cue.h`：`typedef void (*StopSeFn)(void *);`（无参数、只 context）。
2. `stage.h`：构造签名在 voice 之后增 `StopSeFn stop_se = nullptr, void *stop_context = nullptr`（**默认参数必需**，否则 `tests/` 中十余处 `Stage(...)` 全部要改）；成员 `mStopSe`/`mStopContext`；`mTimedRestoreSuppressed` 在构造函数初始化列表显式置 `false`（不得依赖隐式零初始化）；`autoAdvanceDelayMs()`（条件：`node_kind=="timed"` && `kind==NeedAdvance` && `auto_delay_ms>0` && `!mTimedRestoreSuppressed`）；`timedRestoreSuppressed()` 返回该标志。**不加 flashQueueSize/mapFadeActive**（属 T4 VnView）。
3. `stage.h` 节点进入路径：`StopSeFn` 调用放在 **`applyStep`（约 `stage.h:543`）** 内的节点进入分支（不是 VnView 的 syncNodeVisuals，Stage 不认识 SDL）；正常进入若 `mContent.scene.stop_se_on_enter && mStopSe != nullptr` 调一次 `mStopSe(mStopContext)`；`onAfterRestore` 置 `mTimedRestoreSuppressed = true` 且不调 `mStopSe`；正常 `applyStep` 清 `false`。
4. `vnview.h/.cpp`：完整注入版构造签名在 `voice_context` 之后增 `StopSeFn stop_se = nullptr, void *stop_context = nullptr`（**必须带默认值**，因前面的 voice 参数已有默认值，见 `vnview.h:35-41`）并传给 Stage；简版构造（`vnview.cpp:85`）不传，走默认 `nullptr`。
5. **平台停音链路（复审新增 Important，用户已拍板本轮实现）**：
   - `source/platform/platform_backend.h:12-20` 的 `AudioSink` 新增纯虚 `virtual void stopAllSe() = 0;`。
   - `source/platform/switch_backend.cpp` 的 `SwitchAudioSink` 实现：调用 `Mix_HaltChannel(-1)`（SDL_mixer 停所有未保留通道，channel 0 专供语音不受影响，见 `switch_backend.cpp:271` 的 `Mix_ReserveChannels(1)`）；若 SE 需停语音另议，本轮只停 SE。
   - `tests/test_switch_backend_contract.cpp:52` 的 `VoiceProbe` 测试替身补 `stopAllSe()` 空实现（记录计数以供断言）。
   - `source/main.cpp:311` 之前的 `playSe` 回调旁新增 `stopSe` 回调：取 `backend.audio()->stopAllSe()`。grep `VnView(` 确认只有 `main.cpp:311` 与 `vnview.cpp:85` 内部委托两处调用。
   - 不传 `nullptr`——用户已决定本轮一并实现，真机必须有实际停音。

- [ ] **Step 4: 验证、审查与提交**

全量 host；`grep -rn "VnView(" source/ tests/` 确认无遗漏。提交：
```
git add source/presentation/cue.h source/presentation/stage.h source/vnview.h source/vnview.cpp source/main.cpp source/platform/platform_backend.h source/platform/switch_backend.cpp tests/test_switch_backend_contract.cpp tests/test_timed_node.cpp
git commit -m "feat(presentation): wire timed queries and platform stop-SE callback"
```

---

## Task 4: 渲染层（flash / 底色 / map fade / 定时推进）

**Files:**
- Modify: `source/vnview.cpp`（`render` @310、`renderBackground` @373-390、`renderChoices` @486、`syncNodeVisuals` @280-306、`update` @138-212、`onAfterRestore` @258-277）
- Modify: `source/vnview.h`（新增 FlashCue/队列成员、`mMapFade`、`mTimedElapsed`）

**Goal:** 真机可见的白闪、白底淡入、贴图淡入、TITLE01 定时推进；恢复静默。

- [ ] **Step 1: 定时推进**（依赖 T3 的 `autoAdvanceDelayMs()`）

`update` 中：`NeedAdvance && autoAdvanceDelayMs()>0` 时用原始 `ms` 累加 `mTimedElapsed`；达阈值调 `Stage::handle(Advance)` 一次并清零；若仍在同节点且非末页继续计时（逐页）。timed 生效时跳过 `mPace.shouldAutoAdvance` 路径。`syncNodeVisuals` 换节点重置 `mTimedElapsed`。

- [ ] **Step 2: flash 队列**

装配点必须在 `vnview.cpp:285`（`mLastVisualNodeId = node`）之后、`vnview.cpp:287-289`（`if (!scene.background.present) return`）之前，独立于背景过渡。队列项来自 `mStage.presentation().screen_effects`（`stage.h:54`），仅 `ShouldRenderFlash(type)` 为真者入队；颜色用 `ParseColor`（失败默认白）；队列串行非叠加。`update` 用原始 ms 推进；`render()` 在 `renderChoices()` 之后、`renderHud()` 之前叠全屏色块（保存/恢复 blend mode 与 draw color）。

- [ ] **Step 3: 底色与贴图淡入**

`render()` @310 清屏色改为从 `mStage.content().scene.background.transition.color` 取得（空串沿用 `14,16,26`）；FadeIn 分支底色一致。`renderChoices` map 分支：`mMapFade` 用 `BackgroundFade`，`fade_ms>0` 时 `begin(FadeIn, fade_ms)`，`drawWithAlpha(map_texture, mMapFade.alpha())` 替代 `SDL_RenderCopyEx`；焦点图同一 alpha；label 叠加不受影响。

- [ ] **Step 4: 恢复静默与状态查询**

`VnView::onAfterRestore`（`vnview.cpp:258-277`）显式：`mFlashQueue.clear()`、`mMapFade.reset()`、`mTimedElapsed=0`、`mLastVisualNodeId = mStage.nodeId()`（防后续重装配）。新增 `VnView::flashQueueSize()`/`mapFadeActive()` 只读查询，并在 `tests/test_screen_flash.cpp`（T1 已接线）追加恢复静默断言：`onAfterRestore` 后队列为空、mapFade 非活跃。

- [ ] **Step 5: 验证**

host 全量（接线已在 T1 完成）零回归；Switch `make clean && make` EXIT=0；RomFS 仅 `.gitkeep`。提交：
```
git add source/vnview.cpp source/vnview.h
git commit -m "feat(presentation): render flash, configurable fade底色 and map fade"
```

---

## Task 5: 文档与约束核对

**Files:**
- Verify（只读）: `tests/test_main.cpp`（接线由 T1 完成，本任务只核验两行 include 存在且唯一）
- Modify: `docs/galgame-authoring-guide.md`、`docs/framework-game-contract.md`、`docs/switch-verification-checklist.md`
- Verify: `source/core/` 无表现层字面、`tests/CMakeLists.txt` 未改、`format_version` 不变

**Goal:** 文档与实现一致；所有约束成立。**测试接线已由 T1 一次性完成，本任务只读核验，不得改动 `tests/test_main.cpp`。**

- [ ] **Step 1: 接线核验（只读）**

```bash
grep -n 'test_timed_node.cpp\|test_screen_flash.cpp' tests/test_main.cpp
```
确认两行 include 存在且唯一、位置在 `test_cursor_se.cpp` 之后。全量 host 确认所有新用例 PASS。

- [ ] **Step 2: 文档**

作者指南新增：timed 节点语义与 `autoDelayMs` 用法、`transition.color`、`menuMap.fadeMs`、`scene.stopSeOnEnter`、`screenEffects[flash]` 的颜色与 timing 边界；契约 §相应位置同步；真机清单新增白闪/定时/贴图淡入验收项。

- [ ] **Step 3: 约束 grep**

```bash
grep -rn 'flash\|fadeMs\|screenEffects\|stopSeOnEnter\|timed.*delay' source/core/ || echo "core clean"
git diff --exit-code tests/CMakeLists.txt && echo "CMakeLists unchanged"
grep -n 'format_version' source/manifest/manifest.cpp | head -3
```

- [ ] **Step 4: 提交**

```
git add docs/galgame-authoring-guide.md docs/framework-game-contract.md docs/switch-verification-checklist.md
git commit -m "docs: document timed node, flash, transition color, map fade and stopSe"
```

---

## 依赖关系与审查

T1（core + 接线）→ T2（解析）→ T3（Stage/回调）→ T4（渲染）→ T5（文档/约束）。严格串行，与设计稿 §11 一致。
每任务完成后派独立审查代理审查该任务 diff；Critical/Important 必须修复并复审查异。全部分完成后做一次全分支终审，再合并 main、推送。

## 主要风险

- `main.cpp` 停音回调（已定）：`AudioSink::stopAllSe()` + `SwitchAudioSink::Mix_HaltChannel(-1)` 完整实现，T3 传真实回调，**不得**传 `nullptr`。T3 审查须确认平台链路闭合。
- 恢复态 timed：抑制标志是必需项（复审确认），不可省略。
- SDL 绘制无 host 覆盖：flash 盖屏/贴图淡入的真机视觉必须走 Switch 验收清单。
- `node_kind` 透传完整性：T1 审查须确认所有 `MakeSuspend` 调用点都经该函数填 kind，不存在绕开直接构造 `StepResult` 的路径。
- flash 与 HUD 叠加顺序：T4 审查须确认 flash 在 `renderHud()` 之前绘制（设计稿 §5.2），避免盖住调试 HUD 或与 F1 底色混淆。
