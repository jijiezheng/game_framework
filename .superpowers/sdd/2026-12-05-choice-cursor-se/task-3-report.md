# T3 实施报告 — 恢复静默（光标音）

日期：2026-12-05
分支：`feature/choice-cursor-se`

## 交付内容

- `tests/test_cursor_se.cpp:4`：修正 T2 审查 Minor，头注释改为“T2 已定义 helper、T3 复用”，保留 `test_main.cpp` 接线点说明，未移动 include。
- `tests/test_cursor_se.cpp:12`：显式 include `core/machine.h` / `core/manager.h`，使存档与推进 API 来源清晰。
- `tests/test_cursor_se.cpp:92`：新增 `SaveAtChoiceCursor`，仿 `SaveAtCursorOne`，但直接在 NeedChoice 节点 `CommitSlotSave`，不推进游标、不改变焦点，并断言玩法侧零播放。
- `tests/test_cursor_se.cpp:334`：新增 `cursor_se_restore_silent_then_input`。使用 `MakeChoiceFanout(cursorSe JSON, 3, {})`；按 `attach → LoadSlotSave → StepUntilSuspendOrEnd → onAfterRestore` 恢复，断言恢复瞬间 `ids` / `volumes` 均为空；随后 `ChoiceDown` 焦点从 0 到 1，恰好播放一次，`assetId == "se_cur"`、默认 `volume == 1.0`。

## 测试结果

- 基线：`cmake --build tests/build -j 4` EXIT=0；`./tests/build/core_tests.exe` EXIT=0，**328 个测试，0 个失败，0 处断言失败**。
- T3 后：`cmake --build tests/build -j 4` EXIT=0；`./tests/build/core_tests.exe` EXIT=0；新增用例 `[PASS] cursor_se_restore_silent_then_input`；全量 **329 个测试，0 个失败，0 处断言失败**。
- 构建中出现的 `warning C4530` 来自既有 `tests/test_file_save_backend.cpp:59`，与 T3 无关，未处理。

## 提交 hash

实现提交：`cbe8d15a365142fec6f968642b8ebce4c2ea8f3e`
提交信息：`test(presentation): verify cursor SE stays silent after restore`（1 file changed, 51 insertions(+), 2 deletions(-)）。
本报告单独提交。

## 是否改了生产代码

**未改任何生产代码**（`source/` 无改动，`source/core/` 保持干净；`tests/CMakeLists.txt` 与 `tests/test_main.cpp` 也未改）。

理由：`Stage::onAfterRestore`（`source/presentation/stage.h:181`）只重建视图与 cue 静默标记，不调用 `handle`；光标音仅在 `Stage::handle` 的 `ChoiceUp` / `ChoiceDown` 分支（`stage.h:286`）触发，因此设计稿 §5.4 与不变量 6 已天然成立。T3 按计划定位为补强测试，没有失败需要修复，也未向恢复路径添加任何播放/静默逻辑。未使用异常/RTTI，未做 T4/T5，未改 `docs/` 下设计计划文件。
