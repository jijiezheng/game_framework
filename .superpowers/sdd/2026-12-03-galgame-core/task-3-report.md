# 任务 3 报告：M5 诊断事件总线（最小可订阅实现）

## 状态

DONE_WITH_CONCERNS（实现与验收全部通过；仅有一处简报未规定的边界行为需控制者确认，见"疑虑"）

## 实现了什么

- 新增 `source/core/diag.h`
  - `DiagnosticEvent { std::string type; std::map<std::string,Value> payload; unsigned timestamp_ms; }`
  - `using DiagnosticListener = void (*)(const DiagnosticEvent&, void*);`
  - `class DiagnosticBus`：`Subscribe` / `Emit` / `ListenerCount`，成员 `listeners_`、`depth_` 与简报签名逐字一致。
- 新增 `source/core/diag.cpp`
  - `Subscribe`：空函数指针返回 `Status::InvalidStateRef`（Status 已冻结，复用已有码表示非法参数）；否则追加并返回 `Ok`。
  - `Emit`：无订阅者直接返回；重入深度上限 `kMaxReentrantDepth = 8`，`depth_ >= 8` 时丢弃更深事件；分发前后自增/自减保证复位。
  - 时间戳使用 `std::chrono::system_clock` 墙钟毫秒，仅写入 `event.timestamp_ms`，不参与任何判断。
  - 无 `try/catch`，订阅者异常契约由调用方保证。
- 修改 `source/core/types.h`：按要求补充注释"诊断事件的时间戳只用于记录与展示，绝不参与任何决策路径（见 diag.h）"，未改动任何类型/枚举。
- 新增 `tests/test_diag.cpp`（3 个用例，名称与简报一致）。
- 修改 `tests/CMakeLists.txt`：追加 `test_diag.cpp` 与 `../source/core/diag.cpp`。

## 测试了什么及结果

| 用例 | 断言要点 | 结果 |
| --- | --- | --- |
| `diag_subscribers_receive_events` | 2 个订阅者各收到 1 次；`type` 一致；payload 的 String/Number 类型与取值原样传递；空监听者被拒绝且订阅数不变 | PASS |
| `diag_no_subscribers_no_crash` | 无订阅者连续 `Emit` 安全返回，订阅数保持 0 | PASS |
| `diag_reentrant_emit_stops_at_depth_limit` | 回调内重入 Emit，调用次数恰为 8（且 `<= 8`）；第二次顶层 Emit 后累计 16，证明深度复位 | PASS |

完整套件结果：`12 个测试，0 个失败，0 处断言失败`（3 个新测试 + M1 的 9 个测试）。

## TDD 证据

### RED（先写测试，确认编译失败）

命令：

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build'
```

输出（关键行）：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_diag.cpp.obj
FAILED: [code=2] CMakeFiles\core_tests.dir\test_diag.cpp.obj
F:\ai\game_dev\tests\test_diag.cpp(3): fatal error C1083: 无法打开包含文件: "core/diag.h": No such file or directory
ninja: build stopped: subcommand failed.
```

说明：RED 阶段 CMake 只加入 `test_diag.cpp`，尚未加入 `diag.cpp`，故失败点正是简报预期的 `diag.h` 缺失。

### GREEN（实现后）

命令：

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build && tests\build\core_tests.exe'
```

输出（关键行，编译无告警）：

```
[1/5] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\core\state.cpp.obj
[2/5] Building CXX object CMakeFiles\core_tests.dir\test_state.cpp.obj
[3/5] Building CXX object CMakeFiles\core_tests.dir\test_diag.cpp.obj
[4/5] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\core\diag.cpp.obj
[5/5] Linking CXX executable core_tests.exe
[PASS] diag_no_subscribers_no_crash
[PASS] diag_reentrant_emit_stops_at_depth_limit
[PASS] diag_subscribers_receive_events
[PASS] state_add_remove_item
[PASS] state_add_var_accumulates
[PASS] state_add_var_on_non_number_returns_error
[PASS] state_apply_does_not_mutate_input
[PASS] state_clone_is_deep
[PASS] state_invalid_ref_returns_error
[PASS] state_query_defaults
[PASS] state_set_flag_and_var_ops
[PASS] state_unsupported_op_returns_error
12 个测试，0 个失败，0 处断言失败
```

提交前在最终工作树上重跑了一次完整构建与套件，结果同为 12/12 PASS。

## 修改文件

- 创建 `source/core/diag.h`
- 创建 `source/core/diag.cpp`
- 创建 `tests/test_diag.cpp`
- 修改 `source/core/types.h`（仅新增 2 行注释：时间戳约定）
- 修改 `tests/CMakeLists.txt`（追加 2 个源文件条目）

提交：`dd925c5 feat: M5 diagnostic bus`

## 自审发现

- 逐字核对简报接口：结构体字段名/顺序、`DiagnosticListener` 签名、三个成员函数签名、私有成员均一致。
- 约束检查：无 `<SDL2/*>`、`<switch.h>`；无 `throw/try/catch/dynamic_cast/typeid`；C++11；注释全中文；函数均远短于 50 行。
- 深度语义核对：外层 Emit 记为深度 1，第 8 层仍分发，第 9 层被丢弃，监听者调用恰 8 次，符合"深度达 8 后停止、调用次数 <= 8"。
- 深度复位有测试覆盖（连续两次 Emit 计数翻倍），防止后续诊断被永久静默。
- `Emit` 在无订阅者时提前返回，不读取时钟，与规格伪代码一致。
- 测试断言具备业务敏感性：把上限改成非 8、忘记 `--depth_`、payload 被改写、type 被改写都会失败。
- 未重构任务范围外代码；`types.h` 仅加注释。

## 疑虑

1. **空订阅者的错误码（需确认）**：简报未规定 `Subscribe(nullptr, ...)` 的行为。为避免注册无效回调后在 `Emit` 中空指针崩溃（且遵守"禁止静默吞错"），我选择在入口拒绝并返回 `Status::InvalidStateRef`。该枚举语义（"无效状态引用"）并不贴切，但账本裁决 19 明确"不新增枚举值，如需新错误用已有码"。若控制者认为应改为"接受并在 Emit 跳过"或其它码，改动仅 2 行 + 1 条断言。
2. **分发期间新增订阅者（未处理，未测试）**：若订阅者在回调中再 `Subscribe`，当前实现按索引遍历动态 `listeners_`，新订阅者会收到本轮正在分发的事件。简报未涉及该场景，我按 YAGNI 未加快照机制；如后续需要"事件快照分发"语义，应单独立任务。
