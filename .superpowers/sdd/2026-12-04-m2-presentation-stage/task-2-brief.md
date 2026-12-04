### Task 2: Stage 语义输入、cue 时机与终态行为

**Files:**
- Modify: `source/presentation/stage.h`
- Modify: `tests/test_stage.cpp`

**Interfaces:**
- Consumes: Task 1 的全部接口；`SubmitAdvance` / `SubmitPlayerChoice`（`core/machine.h`）；样例包加载 helper 模式（见 `tests/test_sample_pack.cpp` 的 `LoadSampleGraph`）。
- Produces: `Stage::handle(StageInput)` 的完整分派语义，供 Task 3 的 VnView 调用。

`handle` 分派规则（逐条对应现有 `vnview.cpp:193-250`，不得改序）：

1. `finished()` 为 true 时任何输入返回 false。
2. Error / Ended 态：只有 `Dismiss` 置 finished 并返回 true；其余输入返回 false 且状态不变。
3. `SkipToEnd`：`mCues.onInstantReveal(true)`，`page = pageCount()-1`，返回 true；其他态忽略返回 false。
4. `NeedChoice`：`ChoiceUp` / `ChoiceDown` 在非空选项表上循环移动 `mChoiceIndex`；`Advance` 在未到末页时只翻页，末页才提交当前选项（锁定项直接返回 true 但不提交），先调 `mCues.onInstantReveal(false)` 再 `SubmitPlayerChoice`。
5. `NeedAdvance`：`Advance` 在未到末页时只翻页，末页先 `onInstantReveal(false)` 再 `SubmitAdvance`。

- [ ] **Step 1: 写失败测试**

在 `tests/test_stage.cpp` 追加以下用例。每个测试函数内必须让 `Graph` 局部变量活得比 `Stage` 久（声明顺序：图在前、Stage 在后）。`RecordPlay` 记录 `PlaySeFn` 调用。涉及样例包的用例在 `tests/test_stage.cpp` 内自建一个 helper，写法照抄 `tests/test_sample_pack.cpp:17-24`：创建 `FilesystemResourceProvider` + `LoadGamePack("examples/sample_gamepack", ...)` + `LoadGraphFromPack(...)`；不能跨文件引用 `test_sample_pack.cpp` 匿名 namespace 里的 helper。

- `stage_advance_pages_then_steps_core`：Task 1 的三行图、`pageCount()==2`；第一次 `handle(Advance)` 后 `page()==1` 且 `kind()` 不变；第二次后 `kind()==Ended`、`endingId()=="END_FIXTURE"`。
- `stage_skip_to_end_does_not_advance`：`handle(SkipToEnd)` 后 `page()==pageCount()-1`、`kind()` 仍 `NeedAdvance`。
- `stage_terminal_input_exit`：推进到 Ended；先 `handle(SkipToEnd)` 断言返回 false 且 `finished()==false`；再 `handle(Dismiss)` 断言 true 且 `finished()==true`。
- `stage_error_state_ignores_non_dismiss`：直接构造一个 `Graph`（不经 `LoadGraph`），设 `entry_node_id="NO_SUCH_NODE"`、`nodes` 为空；`load` 后 `kind()==Error`、`error()` 非空、返回 false；`handle(ChoiceUp)` / `handle(SkipToEnd)` 返回 false、`finished()==false`；`handle(Dismiss)` 返回 true、`finished()==true`。
- `stage_choice_navigation_and_locked_submission_is_noop`：样例包图推进到 `SMP_CHOICE`；断言 `choices().size()==2`、按 priority 降序首项为 `e_sample_take` 且 `selectable`；`ChoiceDown` 把 `choiceIndex()` 移到锁定项；`handle(Advance)` 后仍 `NeedChoice`、`nodeId()=="SMP_CHOICE"` 且 `error().empty()`；`ChoiceUp` 回首项后 `handle(Advance)` 进入 `SMP_02` 的 `NeedAdvance`。
- `stage_skip_does_not_replay_cues`：构造含 `immediate` + `play_all` 的 `at_char` SE 的图；`load` 后断言 `RecordPlay` 只有 immediate 一条；`handle(SkipToEnd)` 后断言记录数不变。
- `stage_cue_advance_time_fires_after_ms`：构造含 `after_ms=100` 的 SE；`advanceTime(50)` 无新增，`advanceTime(60)` 新增一条。

- [ ] **Step 2: 运行测试确认 RED**

按 Global Constraints 导出环境变量后运行 host 命令。预期：`handle` 未定义，新用例编译/断言失败。

- [ ] **Step 3: 实现 `Stage::handle` 与 `advanceTime`**

按上面的分派规则实现；`advanceTime` 直接转发 `mCues.advanceTime(delta_ms)`。锁定项判断取 `choices()[mChoiceIndex].selectable`。翻页只改 `mPage`，不触发核心推进。

- [ ] **Step 4: 运行测试确认 GREEN**

预期：133 + 7 = 140 个用例、0 失败。

- [ ] **Step 5: 提交**

```bash
git add source/presentation/stage.h tests/test_stage.cpp
git commit -m "feat: route semantic input and cues through Stage"
```

---

