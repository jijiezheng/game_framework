### Task 5: Stage 非推进挂载入口

**Files:**
- Modify: `source/presentation/stage.h`、`source/vnview.h`
- Test: `tests/test_stage.cpp`

**Interfaces:**
- Consumes: 现有 `Stage::load` 的初始化逻辑、`Stage::onAfterRestore`、`Stage::session()`。
- Produces: `void Stage::attach(const Graph &graph)`：设置 `mSession.graph` 与默认值、清空演出/分页/选项/错误状态，**不推进核心、不调用任何播放回调**；`load` 改为先 `attach` 再 `applyStep(StepUntilSuspendOrEnd(...))`。`VnView::stage()` 返回 `presentation::Stage&`。

- [ ] **Step 1: 写失败测试**

在 `tests/test_stage.cpp` 追加：
- `stage_attach_does_not_advance_or_play`：用 `MakeChoiceChain` 的图与记录回调，`attach(graph)` 后断言 `stage.session().graph == &graph`、SE 记录为空、BGM 记录为空、`stage.kind() == StepResult::Kind::Error`（默认结果未推进）。
- `stage_attach_then_restore_is_silent`：仿照现有 `PrepareRestoreStage` 构造 `StepResult`，`attach` 后把会话推进到该 step 再 `onAfterRestore(step)`，断言快照重建正确且 SE/BGM 回调均零调用。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 2 个用例 FAIL 或编译失败（`attach` 不存在）。

- [ ] **Step 3: 实现**

把 `load` 中除 `applyStep` 外的初始化整体抽成 `attach`，`load` 调用 `attach(graph)` 后保持原 `applyStep` 一行不变；`vnview.h` 增加 `presentation::Stage &stage() { return mStage; }`。不改 `onAfterRestore` 与 `handle` 的语义。

- [ ] **Step 4: 验证 GREEN**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 2 个新用例 PASS，总计 171 个用例全绿；`grep -rn "SDL\|switch.h\|libnx\|assets.h" source/presentation/` 无结果。

- [ ] **Step 5: Commit**

```bash
git add source/presentation/stage.h source/vnview.h tests/test_stage.cpp
git commit -m "feat: add non-advancing Stage attach for silent restore"
```

---

