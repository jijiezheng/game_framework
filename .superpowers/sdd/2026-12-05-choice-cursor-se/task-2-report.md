# Task 2 实施报告 — Stage 焦点移动播放

日期：2026-12-05
分支：feature/choice-cursor-se
基线：d3990d4（T1）

## 改动文件

- `source/presentation/stage.h:282-293`：`Stage::handle` 的 NeedChoice + ChoiceUp/ChoiceDown 分支记录 `before`，更新 `mChoiceIndex` 后仅在索引实际变化、`mPlay != nullptr`、`cursor_se.present` 且 `asset_id` 非空时直接调用 `mPlay(asset_id, volume, mPlayContext)`；不经过 `mCues`/`collectCuesForLine`。
- `tests/test_cursor_se.cpp`：新增匿名 namespace helper `MakeChoiceFanout`（n 条 choice 边单节点 NeedChoice 图，guards[i] 非空时构造恒假 cmp JSON 对象锁定项）、`CursorPlayRecord` / `RecordCursorPlay`（记录 asset_id + volume）；追加 9 个 T2 用例（焦点变化与参数、回绕、单选项、空 choices/非 NeedChoice、缺省、空 asset、连续移动、锁定项、不干扰节点级 SE）及 T1 审查修正（volume 缺失/NaN/inf 回退断言、空 asset 缺省 volume==1.0、头注释改为「T2/T3 将定义」）。
- `tests/test_main.cpp:19`：仅将注释「最终位置」改为「既定接线点」；include 位置与数量未变。
- 未改 `source/core/`、`tests/CMakeLists.txt`、`docs/`。

## 测试结果

- 实现前（红）：`cmake --build tests/build -j 4` EXIT=0；`./tests/build/core_tests.exe` EXIT=1，328 个测试中 5 个失败（22 处断言失败）：`cursor_se_fires_on_focus_change`、`cursor_se_wraps_around`、`cursor_se_repeat_moves_each_fire`、`cursor_se_locked_item_focus_but_no_submit`、`cursor_se_does_not_interfere_with_node_cue`。零播放类用例与新增解析断言均 PASS。
- 实现后（绿）：构建 EXIT=0；`./tests/build/core_tests.exe` EXIT=0，328 个测试、0 个失败、0 处断言失败；16 个 `cursor_se_*` 用例全部 PASS。
- 约束核对：`git diff --exit-code tests/CMakeLists.txt` 与 `git diff --exit-code source/core/` 均通过。

## 提交 hash

- 实现提交：`9e8da95 feat(presentation): play cursor SE on choice focus change`
- 本报告提交：见仓库后续 `docs(sdd): add task 2 report` 提交。

## 遇到的问题与解决

1. 红阶段测试因断言失败后继续访问 `played.ids[1]` 等越界下标而异常终止（EXIT=3，缓冲输出丢失）。解决：所有下标断言改为先校验 `size()` 的短路形式；调试期间临时在 `test_main.cpp` 加无缓冲输出定位崩溃点，定位后已完全还原，最终 diff 仅含允许的注释改动。
2. 文本 JSON 不接受 NaN/inf 字面量（nlohmann 解析直接丢弃整个 doc），无法用 `parseContent(raw)` 覆盖非有限数回退。解决：构造带 `std::numeric_limits<double>::quiet_NaN()` / `infinity()` 的 json 值直接调用同一 `presentation::detail::parseInteraction`，验证回退到 1.0。
3. `MakeChoiceFanout(..., 0, {})` 无 choice 边时核心走 fallback 直达 Ended，无法构造 NeedChoice + 空 choices 状态。解决：按计划备注改为断言「非 NeedChoice 态下 ChoiceDown 零播放」，并注释说明空 choices 由 handle 的 NeedChoice 分支守卫静态保证。
