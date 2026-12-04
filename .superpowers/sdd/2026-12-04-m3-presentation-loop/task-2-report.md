# Task 2 报告：BGM 回调、at_char 入口与 onAfterRestore

- 分支：`m3-presentation-loop`
- BASE：`7bc7ba3`
- 提交：`2b09e88 feat: add BGM callback, at_char entry and silent restore`
- 状态：DONE

## 一、实现内容

### 文件清单

| 文件 | 改动 |
| --- | --- |
| `source/presentation/cue.h` | 新增 public `markAllTriggeredSilently()`（cue.h:99），复用 private `markAllTriggered()`，不调用 `play_`；`onInstantReveal` 的实现与语义未改。 |
| `source/presentation/stage.h` | 新增 `PlayBgmFn` typedef（stage.h:23）；构造扩展为 7 参数，后两个带默认值（stage.h:94-95）；成员 `mPlayBgm` / `mBgmContext`（stage.h:458）；`revealChars` 转发（stage.h:142）；`onAfterRestore`（stage.h:147）；`session()` 非 const 访问器（stage.h:172）；private `replaySnapshot`（stage.h:360）；`applyStep` 中仅 play/stop 策略发 BGM 回调（stage.h:388-393）。 |
| `tests/test_stage.cpp` | 新增 `#include "core/manager.h"`、`BgmRecord` / `RecordBgm`（test_stage.cpp:129）、`RestoreFixture` / `PrepareRestoreStage`（test_stage.cpp:148），追加 5 个用例（test_stage.cpp:531/575/600/627/673）。复用 Task 1 的 `MakeChoiceChain`，未重定义。 |

### 关键语义落地

- `applyStep` 是唯一发 BGM 回调的路径：`bgm.present && mPlayBgm && (policy=="play" || policy=="stop")`，传 `asset_id` / `play` / `fade_ms` / `loop` / context；`continue`、未知 policy、未声明一律不发。
- `replaySnapshot` 从 `graph.entry_node_id` 的 content_raw 起累积，再按 `step.final_state.history` 的 `to_node_id` 逐个累积；复用 `Stage::accumulateSnapshot`（private，未改可见性、未复制逻辑）。router/terminal 节点 content_raw 为空，`parseContent` 返回空视图，累积自然无更新。全程不调回调、不应用 effect、不推进 Session。
- `onAfterRestore`：Error 分支写 `mError` 并返回 false；其余分支 `mStep=step` → `mContent=parseContent(step.content_raw)` → `replaySnapshot` → 再用 `mContent` 调一次 `accumulateSnapshot`（覆盖一次性事件与 node_id）→ `mCues.configure(...)` + `markAllTriggeredSilently()` → 重建 `mDisplay` / `mPage=0` / `mChoiceIndex=0` / `mPageSize` → `mFinished=false` / `mError.clear()` → 返回 true。不重置也不推进 `mSession`，且整条路径无 `PlaySeFn` / `PlayBgmFn` 调用。

## 二、TDD 证据

每 shell 均显式导出环境变量，命令：

```
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

### Step 2 — RED（编译失败）

原始输出片段（MSVC 中文诊断在 shell 捕获时为 GBK→UTF-8 乱码，此处保留错误码、文件与行号；`note` 行的乱码以 `...` 省略）：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
FAILED: [code=2] CMakeFiles/core_tests.dir/test_main.cpp.obj
F:\ai\game_dev\tests\test_stage.cpp(150): error C2039: "session": ... Stage ... 的成员
F:\ai\game_dev\tests\test_stage.cpp(150): error C2660: "RecordCheckpoint": ... 1 个参数
F:\ai\game_dev\tests\test_stage.cpp(154): error C2039: "session": ... Stage ... 的成员
F:\ai\game_dev\tests\test_stage.cpp(158): error C2039: "session": ... Stage ... 的成员
F:\ai\game_dev\tests\test_stage.cpp(160): error C2039: "session": ... Stage ... 的成员
F:\ai\game_dev\tests\test_stage.cpp(541): error C2661: "presentation::Stage::Stage": ... 7 个参数
F:\ai\game_dev\tests\test_stage.cpp(581): error C2039: "revealChars": ... Stage ... 的成员
F:\ai\game_dev\tests\test_stage.cpp(610): error C2039: "onAfterRestore": ... Stage ... 的成员
F:\ai\game_dev\tests\test_stage.cpp(636): error C2661: "presentation::Stage::Stage": ... 7 个参数
F:\ai\game_dev\tests\test_stage.cpp(651): error C2039: "onAfterRestore": ... Stage ... 的成员
F:\ai\game_dev\tests\test_stage.cpp(660): error C2039: "revealChars": ... Stage ... 的成员
F:\ai\game_dev\tests\test_stage.cpp(679): error C2039: "onAfterRestore": ... Stage ... 的成员
ninja: build stopped: subcommand failed.
```

确认 RED：编译因接口缺失失败，未删除任何已实现代码来制造 RED。

### 首次 GREEN 尝试（测试预期写错，非实现缺陷）

```
[PASS] ...
  [ASSERT] F:\ai\game_dev\tests\test_stage.cpp:648: se_count == 2
[FAIL] stage_restore_is_silent (1 处断言失败)
  [ASSERT] F:\ai\game_dev\tests\test_stage.cpp:681: plays.ids.empty()
  [ASSERT] F:\ai\game_dev\tests\test_stage.cpp:686: plays.ids.size() == 1
[FAIL] stage_restore_then_new_cue_can_fire (2 处断言失败)
150 个测试，2 个失败，3 处断言失败
```

原因与修正：
1. `stage_restore_is_silent` 的 S_02 用了 `onSkipPolicy:"play_all"` 的 at_char cue，正常推进 S_02 时 `handle(Advance)` 的 `onInstantReveal(false)` 已把它补播，故恢复前 SE 为 3 条而非 2 条。将该 cue 改为默认 skip 策略，使其在恢复前仍未被触发——这样 `revealChars(999)` / `advanceTime(10000)` 才是真正有效的静默断言。
2. `stage_restore_then_new_cue_can_fire` 里 S_03 的 `se_next` 在 `PrepareRestoreStage` 推进到 S_03 时已触发一次，之后又断言 `plays.ids.empty()` 与 `size()==1` 不成立。改为记录恢复前次数 `se_count`，断言恢复瞬间不变、再次推进到 S_03 后为 `se_count+1` 且末尾是 `se_next`。

### Step 6 — GREEN（最终）

原始输出片段：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
[PASS] stage_bgm_callback_fires_on_play_and_stop
[PASS] stage_reveal_chars_triggers_at_char
[PASS] stage_restore_rebuilds_accumulated_snapshot
[PASS] stage_restore_is_silent
[PASS] stage_restore_then_new_cue_can_fire
150 个测试，0 个失败，0 处断言失败
```

基线 145 + 新增 5 = 150；构建与运行退出码 0。

## 三、自审（读自己的 diff）

审过的 diff：`git diff -- source/presentation/cue.h source/presentation/stage.h tests/test_stage.cpp`（提交前 282 行新增、1 行删除；自审后新增第五节点覆盖未知 BGM policy）。

1. **完整性**：brief Interfaces 中的 5 个产物全部落地，签名逐字一致，`PlayBgmFn` 参数顺序与回调记录 helper 对齐。构造后两个参数带默认值，Task 1 的 145 个 5 参数构造原样编译通过。`markAllTriggeredSilently` 为 public 且只复用 private `markAllTriggered()`；`onInstantReveal` 未改。
2. **代码质量**：成员声明顺序与构造初始化顺序一致（`mPlayBgm`/`mBgmContext` 紧跟 `mPlayContext`），无 `-Wreorder` 警告；`cue.h` 新方法的注释放在 `onInstantReveal` 之后，未错挂原注释。`replaySnapshot` 参数与返回类型按 brief 建议实现，复用私有累积逻辑而非复制。BGM 分支只判断 `present` 与两个 policy，回调非空才调用，不触碰 `mPresentation`（累积已由 `accumulateSnapshot` 完成）。
3. **不过度构建**：未新增计划外字段、辅助类或抽象，未改 `accumulateSnapshot` 的可见性或语义，未改 `handle` / `load` 流程，未引入 C++14+ 语法（项目 C++11）。
4. **测试真的验证行为**：5 个用例分别覆盖 BGM play/stop/continue/未知 policy 的回调事件序列、at_char 阈值与不重复触发、沿历史重演的 sticky 背景（第二节点未声明 bg，若只累积当前节点会失败）、恢复瞬间的 SE/BGM 静默与 cue 全标记、恢复后新 cue 仍可触发。`PrepareRestoreStage` 用 `state.history.size()` 作步号并校验 `RewindToStep` 返回 `Status::Ok`，避免无效回溯造成假阳性。
5. **静默路径逐条排查**：`onAfterRestore` 中唯一的播放相关调用是 `mCues.configure(...)`（仅装载回调，不触发）与 `markAllTriggeredSilently()`（只置位不播）；没有 `onEnter()`、没有 `applyStep()`、没有 `mPlayBgm` 调用、没有 `Submit*` / `StepUntilSuspendOrEnd`。`buildDisplay()` 仅调用测宽回调，不调用播放回调。`stage_restore_is_silent` 用真实计数断言覆盖了该路径；`stage_restore_then_new_cue_can_fire` 证明静默不污染后续正常调度。

## 四、问题

- 无遗留问题，未需要 BLOCKED / NEEDS_CONTEXT。
- 过程中的两个失败均为测试预期写错，已在提交前修正（详见第二节）；实现代码未因此改动。
- brief 未要求为 `onAfterRestore` 的 Error 分支单独加用例（限定追加 5 个），该分支按 brief 字面实现为写 `mError` 并返回 false；未单独测试。
- RED 输出中 MSVC 的本地化诊断在 bash 捕获后中文乱码，错误码与行号完整，已作为证据保留。

## 五、交付状态

- 状态：DONE
- 测试：150 个测试，0 个失败，0 处断言失败
- 提交：`2b09e88 feat: add BGM callback, at_char entry and silent restore`
