# Task 2 报告：Stage 语义输入、cue 时机与终态行为

- 分支：`m2-presentation-stage`
- BASE：`4641be1`（Task 1 完成态，含 fix round 1）
- 提交：`e7063ad feat: route semantic input and cues through Stage`
- 状态：DONE

## 1. 需求与裁定落实

任务要求向 `tests/test_stage.cpp` 追加 brief 指定的 7 个用例，覆盖 `Stage::handle` 的完整分派语义与 `advanceTime` 的 cue 时机行为。

5 条控制器预检裁定的落实情况：

1. **`handle` / `advanceTime` 已在 Task 1 提前完整实现**（`stage.h:110-175`）。本任务**未删除、未回退、未改动** `source/presentation/stage.h`；git diff 显示该文件零改动。因此 brief Step 2 描述的「RED 为 handle 未定义」不成立，改为记录「实现先行、测试验证」（详见第 3 节）。
2. **锁定项提交返回值断言**：在 `stage_choice_navigation_and_locked_submission_is_noop` 中加入 `CHECK(stage.handle(StageInput::Advance));`，钉住 Task 1 fix round 1 的「返回 true 但不提交」修复；同时以 `kind()==NeedChoice` / `nodeId()=="SMP_CHOICE"` / `error().empty()` 三重断言确认未提交到核心。
3. **Error 态可用对象**：`stage_error_state_ignores_non_dismiss` 成功调用 `handle(Dismiss)` 并断言 `finished()==true`；`load` 在 Error 态返回 false 但 `kind()==Error`、`error()` 非空，与裁定一致。
4. **样例包 helper 自建**：在 `tests/test_stage.cpp` 匿名 namespace 内新增 `LoadSampleGraphForStage`，写法照抄 `tests/test_sample_pack.cpp:17-24`（`FilesystemResourceProvider` + `LoadGamePack("examples/sample_gamepack", ...)` + `LoadGraphFromPack`）。为避免与 `test_sample_pack.cpp` 的 `LoadSampleGraph` 在同一 TU 的同一匿名 namespace 内重名冲突，使用不同名称 `LoadSampleGraphForStage`，且不跨匿名 namespace 引用。每个测试函数内 `Graph`（及样例包用例的 `GamePack`）均声明在 `Stage` 之前，生命周期满足要求。
5. **SE 字段使用 v3.1 契约**：两个 cue 用例均通过 `audio.seList` 构造，字段写法照抄 `examples/sample_gamepack/script/story.graph.json`：`assetId` / `onSkipPolicy` / `trigger.mode` / `trigger.charIndex` / `trigger.afterMs`。

## 2. 新增用例清单

| 用例名 | 验证的行为 |
| --- | --- |
| `stage_advance_pages_then_steps_core` | 未到末页 `Advance` 只翻页（`page()==1`、kind 不变、仍 `S_01`）；末页再 `Advance` 才提交核心并结算 `Ended` / `END_FIXTURE` |
| `stage_skip_to_end_does_not_advance` | `SkipToEnd` 只把 `page` 置为 `pageCount()-1`，kind 仍 `NeedAdvance`、节点仍 `S_01` |
| `stage_terminal_input_exit` | Ended 态 `SkipToEnd` 返回 false 且 `finished()==false`；`Dismiss` 返回 true 且 `finished()==true` |
| `stage_error_state_ignores_non_dismiss` | 直接构造 Graph（`entry_node_id="NO_SUCH_NODE"`、nodes 空）；`load` 返回 false、kind `Error`、error 非空；`ChoiceUp`/`SkipToEnd` 返回 false 且 finished 不变；`Dismiss` 返回 true 且 finished 为 true |
| `stage_choice_navigation_and_locked_submission_is_noop` | 选项按 priority 降序（take 在前且 selectable）；`ChoiceDown` 到锁定项后 `Advance` 返回 true 但不提交（三重状态断言）；`ChoiceUp`回首项后 `Advance` 提交并进入 `SMP_02` 的 `NeedAdvance` |
| `stage_skip_does_not_replay_cues` | `load` 只触发 `immediate` 一条；`SkipToEnd` 以 skip 模式瞬间全显，不补播 `play_all` 的 `at_char` cue，记录数不变 |
| `stage_cue_advance_time_fires_after_ms` | `after_ms=100` 的 cue：`advanceTime(50)` 无新增，`advanceTime(60)` 触发一条 `se_timer` |

## 3. RED / GREEN 原始命令输出片段

每个要运行的 shell 都显式导出了 `MSYS_NO_PATHCONV` / `INCLUDE` / `LIB`（命令原文见第 6 节）。

### 3.1 基线（改测试前）

```
$ cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
ninja: no work to do.
[PASS] validator_rejects_unknown_guard_kind
[PASS] validator_router_without_fallback_warning
[PASS] validator_single_unconditional_auto_is_fine
[PASS] validator_undeclared_flag_ref_error
[PASS] validator_undeclared_symbol_ns_variants
[PASS] validator_unreachable_node_warning
[PASS] validator_version_mismatch_error
133 个测试，0 个失败，0 处断言失败
```

### 3.2 写完 7 个新用例后（RED 阶段的如实记录）

**未观察到 RED。** 按控制器裁定 1，`handle` / `advanceTime` 已在 Task 1 完整实现（且 `4641be1` 已含锁定项修复），brief Step 2 预期的「handle 未定义」不成立。为遵守「不得为制造 RED 而删除或回退已有实现」的裁定，未对 `stage.h` 做任何破坏性改动；7 个新用例在首次编译运行即全部通过。此处如实记录为 **「实现先行、测试验证」**：测试的作用是钉住分派语义（尤其是锁定项返回 true 的修复），而非驱动新实现。

### 3.3 GREEN（全量）

```
$ cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
[PASS] stage_advance_pages_then_steps_core
[PASS] stage_bad_content_is_safe
[PASS] stage_choice_navigation_and_locked_submission_is_noop
[PASS] stage_cue_advance_time_fires_after_ms
[PASS] stage_empty_text_has_one_page
[PASS] stage_error_state_ignores_non_dismiss
[PASS] stage_load_exposes_first_page
[PASS] stage_skip_does_not_replay_cues
[PASS] stage_skip_to_end_does_not_advance
[PASS] stage_terminal_input_exit
[PASS] stage_wrap_uses_callback_and_keeps_newlines
[PASS] stage_zero_width_measure_terminates
140 个测试，0 个失败，0 处断言失败
```

预期 140 = 133 + 7，实测一致，0 失败、0 处断言失败。

## 4. 文件清单

| 文件 | 改动 |
| --- | --- |
| `tests/test_stage.cpp` | +170 行：新增 3 个 include（game_pack / filesystem_provider 用于样例包 helper）、`using presentation::StageInput`、自建模例包 helper `LoadSampleGraphForStage`、7 个新用例 |
| `source/presentation/stage.h` | **零改动**：`handle` / `advanceTime` 已在 Task 1 实现完毕，无需改动，符合控制器裁定 1 |

提交：`e7063ad feat: route semantic input and cues through Stage`（1 file changed, 170 insertions(+)）。

## 5. 自审发现

读自己的 `git diff -- tests/test_stage.cpp source/presentation/stage.h` 后逐项检查：

- **完整性**：brief 要求的 7 个用例名、断言项全部到位；控制器补充的返回值断言已加入。5 条裁定逐条核对通过。
- **测试真的验证行为**：
  - 翻页 vs 提交核心的区分不是靠状态猜测——第一个用例用 `page()==1` + `kind()` 不变 + `nodeId()=="S_01"` 三重确认第一次 `Advance` 没有提交核心；第二次才断言 `Ended`/`END_FIXTURE`。
  - 锁定项用例同时断言返回 true（钉住修复）与三种状态不变（确认未提交），避免「返回 true 但实际提交了」的漏检。
  - cue 用例用 `PlayRecord` 实际记录 `PlaySeFn` 回调调用次数与 assetId，直接验证触发语义，而非只检查内部标记。
  - `after_ms` 用例用 50/60 两段推进跨越 100ms 阈值，精确验证时机边界。
- **不过度构建**：没有改动 `stage.h`、没有新增生产代码、没有引入新抽象；helper 只做必要的样例包加载，`GamePack`/`Graph` 均为栈对象，无额外资源或遗留状态。
- **生命周期**：所有测试内 `Graph`（样例包用例还有 `GamePack`）均先于 `Stage` 声明，满足 `Stage` 持有 `Graph*` 的契约。
- **命名冲突规避**：helper 命名为 `LoadSampleGraphForStage` 而非 `LoadSampleGraph`，避免与 `test_sample_pack.cpp` 在同一 TU 同一匿名 namespace 内重名导致 ODR 冲突。
- **未发现质量问题**：无冗余断言、无过度耦合、无悬挂引用（`LoadGraphFromPack` 产出的 `Graph` 自持有字符串与 Guard 池，不依赖局部 `provider`）。

## 6. 复现命令

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

## 7. 问题

无阻塞性问题。

- 唯一的偏离是 brief Step 2 的 RED 预期：因 `handle`/`advanceTime` 实现先行且控制器明确禁止为制造 RED 而回退实现，本任务未产生 RED 阶段，已在第 3.2 节如实记录为「实现先行、测试验证」。
- git 提示 `tests/test_stage.cpp` 工作区 LF 将在下次被 Git 触碰时转为 CRLF（仓库 autocrlf 配置所致），不影响编译与测试结果。
