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

