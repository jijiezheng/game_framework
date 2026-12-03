# 任务 6 报告：M4 确定性状态机与运行循环

## 状态

DONE（实现完成，52 个测试全绿，已提交 `4734814`）。

## 实现了什么

### `source/core/types.h`（修改）

按简报追加运行期数据结构，并补齐预检裁决中「`State.history` 由 T6 追加」的缺口：

- `struct HistoryEntry { std::string edge_id; std::string to_node_id; }` —— 一次已消耗的边及其目标节点。
- `struct State` 追加 `std::vector<HistoryEntry> history`。
- `struct ChoiceView { edge_id, label, locked_hint, selectable }` —— 可见选项视图（表现层只读）。
- `enum class SuspendKind { None, NeedAdvance, NeedChoice, Ended }`。
- `struct StepResult`：`Kind{NeedAdvance, NeedChoice, Ended, Error}`（按预检裁决追加 `Error`）+ `node_id / content_raw / ending_id / choices / final_state` + `Status status`（仅 `Error` 有效，其余恒 `Status::Ok`）。
- `struct Session { const Graph* graph; State state; DiagnosticBus* diag; int silent_steps; int max_silent_steps; SuspendKind suspend_kind; }`，默认 `max_silent_steps = 64`。
- 前置声明 `struct Graph;` / `class DiagnosticBus;`，避免 `types.h` 与 `graph.h` / `diag.h` 互相包含。
- `StepResult` / `ChoiceView` / `Session` 均提供默认构造函数，未赋值的结果默认落在错误态，避免被误当成成功结果。

### `source/core/machine.h`（新建）

三个对外入口，与规格 §5.2 的协议一一对应：

```cpp
StepResult StepUntilSuspendOrEnd(Session &session);
StepResult SubmitAdvance(Session &session);
StepResult SubmitPlayerChoice(Session &session, const std::string &edge_id);
```

### `source/core/machine.cpp`（新建，591 行）

严格按规格 §9 的 `SortDeterministic` / `TriggerFallback` / `StepUntilSuspendOrEnd` / `EnterPresentation` / `SubmitAdvance` / `SubmitPlayerChoice` / `FinishTerminal` 实现：

- **确定性排序**：出边与结局规则统一按 `(-priority, decl_index)` 升序。实现上直接比较 `priority` 降序 + `decl_index` 升序，避免 `-INT_MIN` 取负溢出；`(priority, decl_index)` 在图内唯一，`std::sort` 结果稳定可复现。
- **进入节点**：`VisitCurrentNode` 应用一次 `entry_effects`（`ApplyAll` 全有或全无）、把当前节点写入 `state.context["current_node_id"]`、emit `node_entered{node_id, kind}`，再按 `kind` 分派。
- **静默节点**：`router` / `action` 连续自动流转，`silent_steps` 先自增再比较 `> max_silent_steps`，超限 ⇒ `MAX_SILENT_STEPS_EXCEEDED`；无可用 auto 边 ⇒ `NO_AVAILABLE_AUTO_EDGE`。
- **展示节点**：可见性由 `visibility_guard` 决定、可选性由 `guard` 决定；有可选项 ⇒ `NeedChoice`（即使同时存在可用 auto 边也绝不自动走 auto）；无可选项但有可用 auto 边 ⇒ `NeedAdvance`（auto 边留到 `SubmitAdvance` 消费）；可见选项全锁且无 auto ⇒ `ALL_CHOICES_LOCKED`；无任何出边 ⇒ `NO_AVAILABLE_EXIT_ON_PRESENTATION`。两种情形都**不得挂起**，直接走兜底。
- **兜底链**：先 emit `fallback_or_circuit_break{node_id, reason, state_snapshot}`（状态快照用 `json.hpp` 序列化为确定性 JSON 文本，map/set 保证键序稳定），再依次尝试节点 `fallback_target_id` → 图 `global_fallback_target_id` → `FinishTerminal(ending_override_id="system_dead_end")`。节点级兜底优先于图级。
- **结局结算**：显式 override 优先，其次节点 `ending_id`，其次按 `(-priority, decl_index)` 匹配首个 guard 为真的 `Graph.endings` 规则，都没有则 `ending_id` 为空串（不写任何魔法标记）。
- **非法调用**：`SubmitAdvance` / `SubmitPlayerChoice` 先校验 `suspend_kind`，不匹配返回 `Kind::Error` + `Status::InvalidSessionState`；边不存在、来源节点不符、mode 非 `choice`、guard 为假同样返回 `InvalidSessionState`（`Status` 枚举未新增任何值）。
- **错误处理**：guard 求值失败（`UnknownGuardKind` / `InvalidStateRef`）、边 effects 应用失败（`TypeMismatch` / `UnsupportedEffect`）一律向上返回错误码，不静默吞错、不使用异常。
- **不重复进入**：挂起态下再次调用 `StepUntilSuspendOrEnd` 只复算挂起结果，不会二次应用 `entry_effects`、不会二次 emit `node_entered`；会话已结算结局时再次推进返回 `Kind::Error` + `InvalidSessionState`。

### `tests/test_machine.cpp`（新建，12 个用例）

简报要求的 11 个用例全部实现，另加 1 个覆盖控制者裁决中「兜底链断裂 ⇒ `system_dead_end`」的路径：

| 用例 | 覆盖点 |
| --- | --- |
| `machine_presentation_suspends_for_advance_per_line` | 逐句台词挂起、`content_raw` 原样透传、`entry_effects` 恰好一次、history 增长 |
| `machine_choice_priority_over_auto` | 可选项 + 可用 auto ⇒ `NeedChoice`，auto 未被消费 |
| `machine_submit_choice_applies_effects_and_advances` | 提交后 effects 按序生效（7+3=10）、history 增长、抵达目标 |
| `machine_submit_advance_follows_sorted_auto` | `(-priority, decl_index)` 排序取第一条（优先级与声明序两个维度都被断言） |
| `machine_router_auto_step_and_silent_limit_fallback` | 自环 router 超过上限 ⇒ 熔断 + 诊断（reason/node_id/快照），且上限内恰好消费 3 条边 |
| `machine_all_choices_locked_falls_back_with_diag` | 全锁无 auto ⇒ 兜底 + `ALL_CHOICES_LOCKED`，且熔断事件先于兜底目标节点的进入事件 |
| `machine_no_available_exit_falls_back` | 无出边 ⇒ `NO_AVAILABLE_EXIT_ON_PRESENTATION` + 诊断 |
| `machine_terminal_uses_ending_override` | 节点 `ending_id` 优先于结局规则 |
| `machine_terminal_matches_ending_rules` | 按排序匹配首个为真规则；全不成立时 `ending_id` 为空串 |
| `machine_submit_advance_in_wrong_state_returns_error` | 非挂起态提交 ⇒ `Kind::Error` + `Status::InvalidSessionState`（含「NeedChoice 态提交推进」「不存在的选项边」） |
| `machine_global_fallback_chain` | 节点无本地兜底 ⇒ 用图级 `global_fallback_target_id`，且兜底目标确实被进入 |
| `machine_no_fallback_target_ends_with_system_dead_end` | 兜底链断裂 ⇒ `ending_id == "system_dead_end"`，会话进入已结算态 |

### `tests/CMakeLists.txt`（修改）

加入 `test_machine.cpp` 与 `source/core/machine.cpp`。

## 测试与结果

命令（MSVC 19.44 + Ninja，host 构建）：

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build && tests\build\core_tests.exe'
```

结果：**52 个测试，0 个失败，0 处断言失败**（T1–T5 原有 40 个 + 本任务 12 个），退出码 0。
`cmake --build tests/build --clean-first` 全量重建 **0 warning 0 error**（`/W4 /utf-8 /EHs-c- /GR-`）。

## TDD 证据

### RED（第 1 步 → 第 2 步）

先写 `tests/test_machine.cpp` 与 CMake 改动，实现文件尚不存在：

```
CMake Error at CMakeLists.txt:18 (add_executable):
  Cannot find source file:
    F:/ai/game_dev/source/core/machine.cpp
```

补上空的 `machine.cpp` 让 CMake 配置通过后，得到简报预期的编译期 RED：

```
[1/13] Building CXX object CMakeakeFiles\core_tests.dir\test_machine.cpp.obj
FAILED: [code=2] CMakeFiles\core_tests.dir\test_machine.cpp.obj
F:\ai\game_dev\tests\test_machine.cpp(5): fatal error C1083: 无法打开包括文件: core/machine.h: No such file or directory
ninja: build stopped: subcommand failed.
```

### GREEN（第 3 步 → 第 4 步）

实现 `machine.h` / `machine.cpp` 后：

```
[1/4] Building CXX object CMakeFiles\core_tests.dir\test_machine.cpp.obj
[3/4] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\core\machine.cpp.obj
[4/4] Linking CXX executable core_tests.exe
...
52 个测试，0 个失败，0 处断言失败
```

第一次 GREEN 前（实现完成后、修正测试夹具前）的中间状态为 `51 个测试，4 个失败`，四处失败分别是：

1. `CurrentNodeId(session) == "n_line1"` / `"n_pick"` —— 实现未在进入节点时写 `state.context["current_node_id"]`（已修：进入节点即写游标）。
2. `machine_submit_advance_follows_sorted_auto` 的 `NeedAdvance` 断言 —— **测试夹具缺陷**：目标节点 `n_first` 是无出边的 presentation，会走兜底（已改为 terminal）。
3. `fallback_index < entered_index` —— **测试断言缺陷**：取的是首个 `node_entered`（即兜底源节点），应取兜底目标节点的进入事件（已改为按 node_id 定位）。

### 变异探针（验证断言真的能因业务规则变化而失败）

逐个改坏实现、重新编译运行，确认对应用例转红，随后全部还原：

| 探针 | 改动 | 结果 |
| --- | --- | --- |
| A | `EdgeLess` 的 priority 改成升序 | `machine_submit_advance_follows_sorted_auto` 失败（4 处断言） |
| B | `EdgeLess` 的 `decl_index` 改成降序 | `machine_submit_advance_follows_sorted_auto` 失败（4 处断言） |
| C | 兜底 reason 改成 `ALL_LOCKED` | `machine_all_choices_locked_falls_back_with_diag` 失败 |
| D | 取消 `has_selectable` 的 choice 优先分支 | `machine_choice_priority_over_auto`、`machine_submit_choice_applies_effects_and_advances`、`machine_submit_advance_in_wrong_state_returns_error` 共 3 个用例失败 |

探针 D 首次运行时进程以退出码 3 中止（MSVC 调试堆断言）。根因是**测试代码自身**在 `history` 为空时直接下标 `session.state.history[0]`（越界），不是实现缺陷。已把三处 history 下标改为「先断言 size 再下标」，还原探针后重跑：失败以干净的断言形式报告，不再中止进程。

## 修改的文件

- 修改：`source/core/types.h`（追加 `HistoryEntry` / `ChoiceView` / `SuspendKind` / `StepResult` / `Session`，`State` 追加 `history`）
- 新建：`source/core/machine.h`
- 新建：`source/core/machine.cpp`
- 新建：`tests/test_machine.cpp`
- 修改：`tests/CMakeLists.txt`

未改动任何范围外文件（`tests/test_main.cpp` 仅为定位崩溃临时加过 `setvbuf`，已还原，`git diff` 无残留）。

## 自审发现（已修复）

1. **实现缺口**：进入节点时未写 `state.context["current_node_id"]`，导致表现层/存档读不到游标 → 已在 `VisitCurrentNode` 补写。
2. **测试越界**：三处 `history[0]` 未做长度保护，实现回归时会触发调试堆中止而非干净失败 → 已加长度守卫。
3. **状态不一致**：兜底链断裂直接 `FinishTerminal` 时未把 `suspend_kind` 置为 `Ended`，会话状态与结果不一致（再次推进会重入节点并二次应用 `entry_effects`）→ 已在该路径补 `SuspendKind::Ended`。
4. **夹具缺陷**：auto 排序用例的目标节点是无出边 presentation，会误触发兜底 → 改为 terminal。

自审确认：全部函数 ≤50 行（实现最长 `SerializeState` 47 行，运行循环 `RunMachine` 37 行；测试最长 48 行）；注释全部中文；无 `throw`/`try`/`catch`/`dynamic_cast`/`typeid`（`rg -w` 核对为空）；`source/core/` 未 include `<SDL2/*>` 与 `<switch.h>`；未新增 `Status` 枚举值；未修改范围外代码。

## 疑虑 / 需控制者知悉

1. **兜底链深度上限（新增行为，规格未写）**：规格 §9 的 `TriggerFallback` 是递归实现，若兜底目标互相指向会无限递归。实现改为迭代循环，并加了一个「兜底跳转次数上限」，上限取 `max_silent_steps`（默认 64）；超限即以 `system_dead_end` 收尾。正常剧本（兜底链长度 < 64）行为与规格完全一致，超限属于规格未覆盖的病态图。
2. **`StepUntilSuspendOrEnd` 在会话已结算（`suspend_kind == Ended`）时返回 `Kind::Error` + `InvalidSessionState`**，而不是重复返回上一次的 `Ended` 结果。理由：避免重复结算结局，也避免重入终局节点导致 `entry_effects` 二次生效。若控制者希望「重复推进返回同一个 Ended 结果」，需要额外把结算出的 `ending_id` 落到状态里，请裁定。
3. **挂起态重复调用 `StepUntilSuspendOrEnd` 走「复算挂起结果」**：不重入节点、不重复应用 `entry_effects`、不重复 emit `node_entered`（规格未定义该场景，按「entry_effects 只在进入节点时应用一次」的不变量处理）。
4. **`SubmitPlayerChoice` 的校验范围**按规格 §9 的三条 assert 实现（来源节点、mode 为 choice、guard 为真），**未**额外校验 `visibility_guard`；即表现层若提交不可见选项的 edge_id，核心会接受。是否需要补可见性校验请裁定。
5. **与 T7 的衔接点**：`transition_taken` 事件在「边 effects 已应用、`current_node_id` 已指向目标、目标 `entry_effects` 尚未应用」的时刻发出，正好是规格 §11 要求的回溯快照时点。T7 可用 `DiagnosticListener` 的 `ctx` 指向 `Session`，在收到 `transition_taken` 时拷贝 `session.state` 作为 checkpoint，无需核心额外加钩子。另：`read_nodes` 的累积本任务未实现（规格 §11 属 M6 职责），T7 可同样订阅 `node_entered` 自行累积。
6. **`fallback_or_circuit_break` 的 `state_snapshot`**：诊断负载的 `Value` 只能放标量，故状态快照用 `json.hpp` 序列化为 JSON 文本字符串（`machine.cpp` 因此引入 `json.hpp`，与 `graph.cpp` 一致）。
7. **GCC 侧证据缺失**：本机只有 MSVC 可用（与前序任务相同），`-fno-exceptions -fno-rtti` 的 GCC 编译证据仍待 T8 的 aarch64 交叉编译步骤覆盖。

---

# 修复轮 1/1：审查发现逐条修复（追加）

**状态**：DONE —— 8 条发现全部落地，新增 9 个用例，全套 **64 个测试 0 失败 0 断言失败**，清量重建 0 warning。
基线说明：进入本轮时仓库已含 `7c3b768`（校验器补强）与 `c3260b2`（规格 §5.3-9 改写），基线为 **55 个用例**。

## 逐条修复内容

### 1.【重要】兜底链深度上限不再复用 `max_silent_steps`

- `machine.cpp` 新增独立常量 `const int kMaxFallbackHops = 8;`；`HandleFallback` 的熔断判断改为 `hops > kMaxFallbackHops`，`RunMachine` 不再计算 `hop_limit`，`max_silent_steps` 只影响静默节点的连步步数。
- 修复前 `max_silent_steps = 1` 会把两级兜底链在第一跳后判裂、以 `system_dead_end` 收尾，永远走不到图级 `global_fallback_target_id`；修复后两级兜底链正常走完。

### 2.【重要】补齐 `visibility_guard` 可见性过滤的测试

`CollectVisibleChoices` 的「可见性过滤先于可选性判断」语义此前无任何夹具覆盖，本轮补三个用例：

- `machine_hidden_choice_is_filtered_out`：一条无条件可见的 choice + 一条 `visibility_guard` 为假但自身 guard 通过的 choice ⇒ `choices.size() == 1`，隐藏项不在其中（证明可见性过滤先于可选性判断）。
- `machine_hidden_locked_choice_keeps_selectable_choice`：可见且可选项 + 隐藏且锁定项 ⇒ 结果仍为 `NeedChoice`，可见列表只含可选项。
- `machine_only_hidden_choice_is_never_offered`：唯一 choice 被隐藏（自身 guard 通过）⇒ 系统不得把不可见项交给玩家（结果不是 `NeedChoice`、`choices` 为空），按规格 §9 `EnterPresentation` 走 `NO_AVAILABLE_EXIT_ON_PRESENTATION` 兜底。

### 3.【重要】补「可见选项全锁 + 存在可用 auto ⇒ `NeedAdvance`」用例

- `machine_locked_choice_with_usable_auto_suspends_for_advance`：一条可见但被 guard 锁住的 choice + 一条可用 auto 边 ⇒ 结果为 `NeedAdvance`、锁定项仍可见但 `selectable == false`，且 **`fallback_or_circuit_break` 事件数为 0**（有可用 auto 时不得因选项全锁而兜底）。

### 4.【重要】补 `NO_AVAILABLE_AUTO_EDGE` / `NO_AVAILABLE_AUTO_EDGE_ON_ADVANCE` 两条 reason 的用例

- `machine_router_without_edges_falls_back_with_no_available_auto_edge`：router 节点无任何出边 ⇒ reason 为 `NO_AVAILABLE_AUTO_EDGE`，且兜底目标 `n_dead` 被真正进入。
- `machine_advance_without_available_auto_edge_falls_back`：presentation 以可用 auto 边挂起（`NeedAdvance`）后，测试把该边的 guard 换成恒假条件（`DisableEdgeGuard` 辅助函数，模拟边在挂起期间失效），`SubmitAdvance` ⇒ reason 为 `NO_AVAILABLE_AUTO_EDGE_ON_ADVANCE`，且落到**兜底目标** `n_after`（而非 auto 边目标 `n_next`）。

### 5.【重要】结构性失败产生 `fallback_or_circuit_break` 诊断事件（对齐规格 §5.3-9 新表述）

- `EmitFallback` 更名为 `EmitFailure`（事件类型不变，仍是 `fallback_or_circuit_break`），并新增 `MakeStructuralFailure`：发出诊断事件 + 返回显式 `Status`，**不进入兜底链**（硬错误不被兜底掩盖）。
- 覆盖的失败点与 reason：
  - guard 求值失败（auto 边 / choice 边 / 可见性 guard / 结局规则 / `SubmitPlayerChoice` 的 guard）⇒ `GUARD_EVAL_FAILED`；
  - effects 应用失败（边 effects / 节点 `entry_effects`）⇒ `EFFECT_APPLY_FAILED`；
  - 当前节点不存在 ⇒ `NODE_NOT_FOUND`；
  - 挂起态节点类型不是 `presentation` ⇒ `NODE_KIND_MISMATCH`（配合发现 6）；
  - 未知节点 kind ⇒ `INVALID_NODE_KIND`。
- 新增用例 `machine_guard_failure_emits_diagnostic_and_error`（`Status::InvalidStateRef` + reason `GUARD_EVAL_FAILED` + 兜底目标**未**被进入）与 `machine_effect_failure_emits_diagnostic_and_error`（`Status::TypeMismatch` + reason `EFFECT_APPLY_FAILED` + 兜底目标**未**被进入）。
- 说明：协议误用类错误（非挂起态提交推进、提交不存在的选项边等）仍只返回 `Status::InvalidSessionState` 而不发诊断事件 —— 它们是可由调用方改正的调用错误，不是规格 §5.3-9 所说的「不可恢复的结构性失败」，且与控制者此前对 `SubmitAdvance`/`SubmitPlayerChoice` 的裁决一致。

### 6.【小改】`ResumeSuspended` 校验节点 kind

`node->kind != "presentation"` 时返回 `InvalidSessionState`（并按发现 5 发出 `NODE_KIND_MISMATCH` 诊断），不再拿非展示节点去跑 `DecidePresentation`。

### 7.【小改】错误结果携带状态快照

`MakeError` 改为 `MakeError(const Session &session, Status status)`，`final_state` 填入出错时的 `session.state`；全部 16 处调用点同步更新。

### 8.【小改】删除 `EvalOptional` 包装

`EvalOptional` 与 `EvaluateGuard` 重复实现了「空 guard 视为恒真」约定，而 `EvaluateGuard` 本身已有该行为（`guard.cpp:201`）。删除包装，4 处调用点直接调用 `EvaluateGuard`，语义完全一致。

## 覆盖测试名（新增 9 个）

```
machine_fallback_chain_depth_limit_is_independent_of_silent_steps
machine_hidden_choice_is_filtered_out
machine_hidden_locked_choice_keeps_selectable_choice
machine_only_hidden_choice_is_never_offered
machine_locked_choice_with_usable_auto_suspends_for_advance
machine_router_without_edges_falls_back_with_no_available_auto_edge
machine_advance_without_available_auto_edge_falls_back
machine_guard_failure_emits_diagnostic_and_error
machine_effect_failure_emits_diagnostic_and_error
```

## 命令与输出

聚焦测试（改动代码所在文件）：

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake --build tests/build && tests\build\core_tests.exe'
```

```
[PASS] machine_advance_without_available_auto_edge_falls_back
[PASS] machine_all_choices_locked_falls_back_with_diag
[PASS] machine_choice_priority_over_auto
[PASS] machine_effect_failure_emits_diagnostic_and_error
[PASS] machine_fallback_chain_depth_limit_is_independent_of_silent_steps
[PASS] machine_global_fallback_chain
[PASS] machine_guard_failure_emits_diagnostic_and_error
[PASS] machine_hidden_choice_is_filtered_out
[PASS] machine_hidden_locked_choice_keeps_selectable_choice
[PASS] machine_locked_choice_with_usable_auto_suspends_for_advance
[PASS] machine_no_available_exit_falls_back
[PASS] machine_no_fallback_target_ends_with_system_dead_end
[PASS] machine_only_hidden_choice_is_never_offered
[PASS] machine_presentation_suspends_for_advance_per_line
[PASS] machine_router_auto_step_and_silent_limit_fallback
[PASS] machine_router_without_edges_falls_back_with_no_available_auto_edge
[PASS] machine_submit_advance_follows_sorted_auto
[PASS] machine_submit_advance_in_wrong_state_returns_error
[PASS] machine_submit_choice_applies_effects_and_advances
[PASS] machine_terminal_matches_ending_rules
[PASS] machine_terminal_uses_ending_override
```

完整套件（清量重建）：

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build --clean-first && tests\build\core_tests.exe'
```

```
64 个测试，0 个失败，0 处断言失败
```

`--clean-first` 全量重建输出中无任何 warning / error（`/W4 /utf-8 /EHs-c- /GR-`）。

## 变异探针（证明新断言会因业务规则变化而失败）

逐个改坏实现、重新编译运行、确认对应用例转红后全部还原：

| 探针 | 改动 | 转红用例 |
| --- | --- | --- |
| A | 兜底熔断改回 `max_silent_steps` | `machine_fallback_chain_depth_limit_is_independent_of_silent_steps`（2 处断言） |
| B | 删掉 `visibility_guard` 过滤 | `machine_hidden_choice_is_filtered_out`、`machine_hidden_locked_choice_keeps_selectable_choice`、`machine_only_hidden_choice_is_never_offered` |
| C | 「有可见（锁定）选项时不再走 auto」 | `machine_locked_choice_with_usable_auto_suspends_for_advance`（3 处断言） |
| D | guard 求值失败时不再发诊断事件 | `machine_guard_failure_emits_diagnostic_and_error`（3 处断言） |

（探针 A–D 同时在位时共 6 个用例转红；单独还原后 64 个用例全绿。）

## 修改的文件

- `source/core/machine.cpp`：常量区新增 `kMaxFallbackHops` 与 5 条结构性失败 reason；`MakeError` 改签名并携带状态快照；`EmitFallback` → `EmitFailure`；新增 `MakeStructuralFailure`；`EvalOptional` 删除；`ResumeSuspended` 增加 kind 校验；`HandleFallback` 改用独立跳数上限；结构性失败点补诊断事件。
- `tests/test_machine.cpp`：新增 9 个用例 + 8 份剧本夹具 + `HasChoice` / `DisableEdgeGuard` 两个辅助函数。
- `source/core/machine.h`、`source/core/types.h`：**本轮无需改动**（接口与数据结构未变）。

## 自审

- 函数长度：实现最长 `SerializeState` 47 行、`RunMachine` 38 行、`VisitCurrentNode` 33 行；测试最长 48 行 —— 全部 ≤50 行。
- 无 `throw` / `try` / `catch` / `dynamic_cast` / `typeid`（`rg -w` 核对为空）；无 `<SDL2/*>` 与 `<switch.h>`；未新增 `Status` 枚举值；未改动范围外文件（`machine.h` / `types.h` 本轮未动）。
- 注释全部中文；未做发现 8 条以外的任何重构。

## 遗留疑虑

1. `kMaxFallbackHops = 8` 的取值是本次裁决给定的经验值，未与「典型剧本最长兜底链长度」对齐；若将来剧本出现超过 8 级的兜底链，会以 `system_dead_end` 收尾。
2. 结构性失败复用 `fallback_or_circuit_break` 事件类型（按裁决），该事件因此同时承载「兜底/熔断」与「硬错误」两类语义，订阅方需要靠 `reason` 区分。
3. `NO_AVAILABLE_AUTO_EDGE_ON_ADVANCE` 在单图单会话内实际不可达（挂起期间状态冻结，auto 边的 guard 结果不会变化），该用例通过「测试改写边的 guard」模拟边在挂起期间失效来覆盖此路径；若认为该场景不现实，可由控制者裁定删除该用例与对应代码分支。

## 报告路径

`F:\ai\game_dev\.superpowers\sdd\2026-12-03-galgame-core\task-6-report.md`
