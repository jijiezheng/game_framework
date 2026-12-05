# T5 报告：测试接线与约束核验

## 核验项（只读，无生产代码改动）

| 核验 | 结果 |
|---|---|
| `tests/test_main.cpp` include 唯一性 | `#include "test_cursor_se.cpp"` 恰好出现一次（第 20 行） |
| include 位置 | 位于 `#include "test_line_cursor_restore.cpp"` 之后，helper 可见（T3 复用 `SaveAtChoiceCursor` / `MakeChoiceFanout`） |
| `source/core/` 表现层字面 | `grep -rn 'cursorSe\|cursor_se\|焦点音\|光标音' source/core/` 无输出（core clean） |
| `tests/CMakeLists.txt` | `git diff 69fa5af..HEAD --exit-code tests/CMakeLists.txt` 通过，未改动 |
| `format_version` | 保持 `1`，解析非法值静默降级、未提升 |
| 全量 host 测试 | 329 个测试，0 失败，0 处断言失败，EXIT=0 |
| 无关文件未提交 | `project-analysis-bundle.md` / `tools/bundle_for_analysis.py` 仍为未跟踪，未纳入提交 |

## 说明

T5 按计划为只读核验任务：`test_cursor_se.cpp` 的接线由 T1 一次性完成，本任务不修改 `test_main.cpp`。所有约束成立，无需修复。
