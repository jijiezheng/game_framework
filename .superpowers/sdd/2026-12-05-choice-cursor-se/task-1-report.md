# T1 实施报告 — 解析与视图结构（光标音）

日期：2026-12-05
分支：`feature/choice-cursor-se`

## 改动文件

- `source/presentation/content.h:120`：新增 `CursorSeSpec { asset_id, volume=1.0, present=false }`；`InteractionView` 增 `CursorSeSpec cursor_se`；`parseInteraction`（`content.h:502`）在 `interaction` 为对象时读取 `cursorSe`，仅对象形态置 `present=true`，`assetId` 走 `detail::str`（不支持蛇形别名），`volume` 走 `detail::number(..., 1.0)` 后钳到 `[0,1]`；非有限值回退 1.0。无 interaction 对象时仍在函数开头提前返回，行为不变。
- `tests/test_cursor_se.cpp`：新建，含 6 个解析用例（`cursor_se_absent_keeps_default` / `cursor_se_parsed_full` / `cursor_se_requires_interaction_object` / `cursor_se_non_object_absent` / `cursor_se_empty_asset_id_means_no_play` / `cursor_se_volume_clamped`）。文件头注明由 `test_main.cpp` include、后续任务复用其 helper。
- `tests/test_main.cpp:20`：在 `#include "test_line_cursor_restore.cpp"` 之后加唯一接线点 `#include "test_cursor_se.cpp"`；这是该文件本次唯一改动。

## 测试结果

- **前（RED，加入测试但未实现）**：`cmake --build tests/build -j 4` 编译失败，13 处 `error C2039: "cursor_se": 不是 "presentation::InteractionView" 的成员`（`tests/test_cursor_se.cpp:18` 等），ninja EXIT=2；6 个用例全部无法运行。基线（设计文档记录）：既有 312 个测试全过。
- **后（GREEN）**：编译链接成功；`./tests/build/core_tests.exe` EXIT=0；6 个 `cursor_se_*` 用例全 `[PASS]`；全量 **318 个测试，0 个失败，0 处断言失败**（既有测试无回归）。

## 提交 hash

`d3990d402760ab1645ea814cf5e362c01538a452`
提交信息：`feat(presentation): parse interaction.cursorSe for cursor sound`（3 files changed, 79 insertions(+)）。

## 遇到的问题与解决

1. RED 阶段按 TDD 要求以编译失败（`cursor_se` 符号缺失）作为失败证据，未强行造出可运行的假实现。
2. `volume` 为 NaN/Inf 时普通比较无法钳制，会漏出非法值；在钳制前加 `std::isfinite` 回退 1.0（`<cmath>` 已包含），沿用 `parseLineEventLine` 的既有容错风格。
3. 构建日志出现 `warning C4530`（`test_file_save_backend.cpp:59` 的 `ostream::write` 在 `/EHs-c-` 下），为既有测试文件告警，与本次改动无关，未处理。
4. git 提示新测试文件 LF→CRLF 转换警告，不影响内容，未处理。
5. 约束核验：`source/core/` 无 `cursorSe` / `cursor_se` / 焦点音字面；`git diff --exit-code tests/CMakeLists.txt` 通过；`test_main.cpp` 中 `test_cursor_se.cpp` 仅出现 1 次且位于 `test_line_cursor_restore.cpp` 之后。未使用异常/RTTI，未改 `docs/` 设计与计划文件，未做 T2 及之后任务。
