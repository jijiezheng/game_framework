# T1 实施报告：core 新节点 `timed`

- 分支：`feature/boot-presentation-capabilities`
- 提交：`7550c1f7d645e6e47e63bf8c6d681840cd14d841`（`feat(core): add timed node kind with node_kind passthrough`）

## 改动文件

- `source/core/graph.cpp:86-89`：`IsKnownNodeKind` 白名单增加 `timed`。
- `source/core/types.h:119-134`：`StepResult` 增 `node_kind`（默认空串）。
- `source/core/machine.cpp:398-405`：`MakeSuspend` 填 `node.kind`；`:502-508` timed 与 presentation 同走 `DecidePresentation` 并清零静默步数；`:524` `ResumeSuspended` 接受 timed。
- `tests/test_timed_node.cpp`：新建 4 个 core 用例，自建 `MakeChain`/`MakeTimedChain` 与 Session 构造。
- `tests/test_screen_flash.cpp`：新建占位（仅注释，T2 填内容）。
- `tests/test_main.cpp:21-23`：`test_cursor_se.cpp` 之后一次性接线两个 include。

## 测试结果

- 红（实现前）：`cmake --build tests/build -j 4` 编译失败，`error C2039: "node_kind": 不是 "StepResult" 的成员`（3 处）。
- 绿（实现后）：`333 个测试，0 个失败，0 处断言失败`（存量 329 + 新增 4，零回归）。

## 问题与解决

- 初版兼容用例误断言 presentation 挂起的 `node_kind` 为空；与 `MakeSuspend` 填 `node.kind` 的要求冲突。改为断言默认/结算（`MakeResult`）路径为空，并附带确认 presentation 挂起携带 `"presentation"`。
- 约束核对：`source/core/` 无表现层字面（grep 无匹配）；`tests/CMakeLists.txt` 未改；`format_version` 仍为 1；validator 未改；两行接线 include 唯一。

T1 结束，未触碰 T2 及之后任务。
