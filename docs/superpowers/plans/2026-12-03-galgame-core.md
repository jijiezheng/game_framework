# 通用 Galgame 核心框架（v3.1）实现计划

> **面向 AI 代理的工作者：** 必需子技能：使用 subagent-driven-development（推荐）或 executing-plans 逐任务实现此计划。步骤使用复选框（`- [ ]`）语法来跟踪进度。

**目标：** 在 `source/core/` 实现平台无关的六模块 galgame 核心（状态、条件、校验、状态机、诊断、存档回溯），配 host 单测，做到换剧本图 JSON 即可换游戏。

**架构：** 核心只处理 `State`、`Guard`、`Graph`、`StepResult` 等纯数据，不 include `SDL2`/`switch.h`，不解析表现层 `content`（以不透明字符串透传）。表现层/平台层在核心之外，本期不改造 `vn.cpp`/`main.cpp`。错误统一走 `Status` 错误码 + 输出参数，不使用异常/RTTI。

**技术栈：** C++11、`std::map`/`std::set`/`std::vector`、header-only nlohmann json（仅加载/序列化用）、自研零依赖断言框架、CMake host 构建 + Switch 交叉编译语法检查。

**规格：** `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`（执行者必读两份文档，冲突以规格为准）。

---

## 全局约束

- C++11；核心目录 `source/core/` 不得 include `<SDL2/*>` 或 `<switch.h>`。
- 编译标志含 `-fno-exceptions -fno-rtti`（沿用 `Makefile:57`）；禁用 `throw`/`try`/`catch`/`dynamic_cast`/`typeid`。
- 代码注释全部使用中文；单个函数长度不得超过 50 行（全局 AGENTS.md）。
- 所有新功能必须有对应单元测试；测试断言必须能因业务规则变化而失败。
- 剧本图 JSON 版本为 `3.1`；`content` 为不透明对象，核心仅以 `std::string content_raw` 保存与透传（语义等价、键序保持，核心不解析）。
- 出边排序恒为 `(-priority, decl_index)` 升序；`decl_index` 取声明数组下标。
- 错误只用 `Status` 枚举返回，禁止异常；禁止静默吞错。
- 诊断订阅者用函数指针 + `void*`，必须 noexcept 语义（无异常可捕获）；重入 emit 深度上限为 8。
- 非 git 仓库：任务中的 Commit 步骤若 `git rev-parse --is-inside-work-tree` 失败则记录跳过，不得谎报已提交。
- host 编译器当前未安装：Task 1 首步必须尝试定位/安装并实际运行；装不上则如实标注"已编写未运行"并停止声称通过。

## 审查重点（Review Focus）

- **剧情键名拼错/引用未声明符号**：`guard`/`effect` 引用 `declarations` 之外的键 ⇒ 期望 M3 报 ERROR 阻断，而不是运行时静默取默认值。钉住测试：`test_validator.cpp::validator_undeclared_flag_ref_error`。
- **重复 id 剧本**：重复 `node.id`/`edge.id` 导致 `std::map` 覆盖、排序漂移 ⇒ 期望加载期返回 `Status::InvalidGraph`。钉住测试：`test_loader.cpp::loader_rejects_duplicate_ids`。
- **非数值参与 `add_var` / `cmp`**：`add_var` 作用于字符串变量或 `cmp <` 混合类型 ⇒ 期望返回错误码/确定性 false，不得静默置 0 或崩溃。钉住测试：`test_state.cpp::state_add_var_on_non_number_returns_error`、`test_guard.cpp::guard_cmp_type_mismatch_is_deterministic`。
- **全锁选项软锁**：可见 choice 全部不可选且无 auto ⇒ 期望 `TriggerFallback` + `fallback_or_circuit_break` 诊断，不得挂起一排灰选项。钉住测试：`test_machine.cpp::machine_all_choices_locked_falls_back_with_diag`。
- **回溯越界/历史截断**：回溯目标 step 不存在或早于已截断历史 ⇒ 期望 `Status::RewindTargetNotFound`，不得恢复半状态。钉住测试：`test_manager.cpp::manager_unknown_rewind_step_after_truncate_returns_error`。
- **诊断订阅者重入**：订阅者回调里再次 emit ⇒ 期望达到深度上限后停止，不栈溢出。钉住测试：`test_diag.cpp::diag_reentrant_emit_stops_at_depth_limit`。

---

## 文件结构

```
source/core/types.h           公共数据结构、Status、Value、StepResult、Session 声明
source/core/state.h/.cpp      M1 Query/Apply/ApplyAll/cloneState/状态序列化
source/core/guard.h/.cpp      M2 EvaluateGuard / resolveOperand / compareValues
source/core/diag.h/.cpp       M5 DiagnosticBus / DiagnosticEvent
source/core/graph.h/.cpp      图数据结构 + 剧本 JSON 加载器（opaque content）
source/core/validator.h/.cpp  M3 ValidateGraph / ValidationReport
source/core/machine.h/.cpp    M4 StepUntilSuspendOrEnd / SubmitAdvance / SubmitPlayerChoice
source/core/manager.h/.cpp    M6 槽位存档 / 回溯 / 全局状态 / SaveBackend 接口
tests/test_harness.h          零依赖 TEST/CHECK 断言框架
tests/test_main.cpp           测试入口
tests/CMakeLists.txt          host 测试构建
tests/test_state.cpp          M1 测试
tests/test_guard.cpp          M2 测试
tests/test_diag.cpp           M5 测试
tests/test_loader.cpp         加载器测试
tests/test_validator.cpp      M3 测试
tests/test_machine.cpp        M4 测试
tests/test_manager.cpp        M6 测试
tests/test_integration.cpp    端到端剧本跑通
docs/superpowers/plans/2026-12-03-galgame-core.md  本计划
```

一起变更的文件按职责放在一起；禁止为单处使用引入抽象。

---

## 任务 1：M1 状态模型与原子变更器 + host 验证闭环

**文件：**
- 创建：`source/core/types.h`（仅本任务需要的 `Status`/`Value`/`StateRef`/`Effect`/`State`）
- 创建：`source/core/state.h`、`source/core/state.cpp`
- 创建：`tests/test_harness.h`、`tests/test_main.cpp`、`tests/CMakeLists.txt`、`tests/test_state.cpp`

**Interfaces：**

```cpp
enum class Status { Ok, InvalidStateRef, UnsupportedEffect, TypeMismatch, InvalidGraph,
                    UnknownGuardKind, NodeNotFound, RewindTargetNotFound, InvalidSessionState };
struct Value { enum class Type { Null, Bool, Number, String } type; bool b; double num; std::string str; };
struct StateRef { std::string ns, key; Value default_value; };   // ns: "flag"|"var"|"collection"|"context"
struct Effect { std::string op, key; Value value; };
struct State { std::map<std::string,bool> flags;
               std::map<std::string,Value> variables;
               std::map<std::string,std::set<std::string>> collections;
               std::map<std::string,Value> context;
               std::vector<HistoryEntry> history; };
Status Query(const State&, const StateRef&, Value& out);
Status Apply(const State&, const Effect&, State& out);
Status ApplyAll(const State&, const std::vector<Effect>&, State& out);
```

- [ ] **步骤 1：确认 host 编译器可用**

运行 `g++ --version`（或 `clang++ --version`）。若不可用，尝试安装 MinGW-w64（如 `winget install -e --id MinGW.Win64` 或 MSYS2 `pacman -S mingw-w64-x86_64-gcc`）。若安装失败：记录阻塞、停止声称测试已运行，并继续以交叉编译器做语法检查。

- [ ] **步骤 2：编写失败的测试** `tests/test_state.cpp`

测试名与断言：
```cpp
TEST(state_query_defaults) { // flag 默认 false、var 默认 ref.default_value、collection 默认空集、未知 ns 返回 Status::InvalidStateRef
TEST(state_apply_does_not_mutate_input) { // Apply 后原 State 逐字段不变，out 含新值
TEST(state_set_flag_and_var_ops) { // set_flag/set_var 写入正确类型
TEST(state_add_var_accumulates) { // 同一 effect 连续 ApplyAll 两次，结果等于起始值 + 2*delta
TEST(state_add_remove_item) { // add_item/remove_item 对集合幂等且确定
TEST(state_add_var_on_non_number_returns_error) { // 字符串变量 add_var 返回 Status::TypeMismatch，变量不变
TEST(state_invalid_ref_returns_error) { // 未知 namespace 返回 Status::InvalidStateRef
TEST(state_unsupported_op_returns_error) { // 未知 op 返回 Status::UnsupportedEffect
TEST(state_clone_is_deep) { // 对 clone 修改集合不影响原 State
```

- [ ] **步骤 3：运行测试验证失败**

运行：`cmake -S tests -B tests/build && cmake --build tests/build && tests/build/core_tests`
预期：FAIL（`types.h`/`state.h` 不存在，编译失败）。

- [ ] **步骤 4：实现**

在 `types.h` 定义上述结构；`Value` 用 tagged struct（四个字段，不复用 `json`）。`State` 用 `std::map`/`std::set` 保证确定性遍历。`Apply` 先完整拷贝 `State` 再改副本。未知 op/ns 返回对应 `Status`。函数体不超过 50 行，必要时拆私有辅助函数。

- [ ] **步骤 5：运行测试验证通过**

运行同上命令。预期：9 个测试全部 PASS。

- [ ] **步骤 6：Commit**

`git add source/core tests && git commit -m "feat: M1 state and effect engine"`；若非 git 仓库则记录跳过。

---

## 任务 2：M2 纯函数条件求值器

**文件：**
- 修改：`source/core/types.h`（追加 `Operand`/`Guard`/`CompareOp`）
- 创建：`source/core/guard.h`、`source/core/guard.cpp`
- 创建：`tests/test_guard.cpp`；修改：`tests/CMakeLists.txt`（加入 `test_guard.cpp`）

**Interfaces：**

```cpp
struct Operand { bool is_ref; Value constant; StateRef ref; };
enum class CompareOp { Eq, Ne, Lt, Le, Gt, Ge };
struct Guard { std::string id; std::string kind;  // "and"|"or"|"not"|"cmp"|"contains"
               std::vector<const Guard*> children; Guard* child;  // 均为非拥有指针；树节点由持有者保活且地址稳定（C++11 禁止 vector<Guard> 自嵌入）
               StateRef left; Operand right; CompareOp cmp; StateRef collection; Operand item; };
Status EvaluateGuard(const Guard* guard, const State& state, bool& out, DiagnosticBus* diag);
```

- [ ] **步骤 1：编写失败的测试** `tests/test_guard.cpp`

```cpp
TEST(guard_null_is_true) { // guard == nullptr 时 out == true
TEST(guard_and_or_short_circuit) { // and 遇 false 不求值后续子节点（用诊断计数断言）；or 遇 true 同理
TEST(guard_not_inverts)
TEST(guard_cmp_numeric_and_string) { // 数值 >= / 字符串 == 按规格取值
TEST(guard_cmp_type_mismatch_is_deterministic) { // 数值与字符串比较返回固定 false，重复调用一致
TEST(guard_contains_collection) { // 常量与 StateRef 两种 item
TEST(guard_eval_is_pure) { // 求值前后 State 逐字段相等；同一输入连续 3 次结果相同
TEST(guard_unknown_kind_returns_error) { // Status::UnknownGuardKind
TEST(guard_bad_ref_propagates_error) { // 非法 ns 返回 Status::InvalidStateRef
```

- [ ] **步骤 2：运行测试验证失败**：`cmake --build tests/build && tests/build/core_tests`；预期编译失败（`guard.h` 缺失）。

- [ ] **步骤 3：实现**

递归求值；`and`/`or` 短路且每次叶子/组合 emit `guard_evaluated`（`diag` 为 null 时不 emit）。`resolveOperand` 对 `is_ref` 调 `Query`。比较：同类型数值按运算符，字符串仅 `Eq/Ne`，其余固定 false。`Guard*` 空指针表示无条件真。函数 ≤50 行，长分支拆辅助函数。

- [ ] **步骤 4：运行测试验证通过**：预期 9 个新测试 PASS 且 M1 测试仍 PASS。

- [ ] **步骤 5：Commit**：`git commit -m "feat: M2 pure guard evaluator"`（非 git 则记录跳过）。

---

## 任务 3：M5 诊断事件总线（最小可订阅实现）

**文件：**
- 创建：`source/core/diag.h`、`source/core/diag.cpp`
- 创建：`tests/test_diag.cpp`；修改：`tests/CMakeLists.txt`

**Interfaces：**

```cpp
struct DiagnosticEvent { std::string type; std::map<std::string,Value> payload; unsigned timestamp_ms; };
using DiagnosticListener = void (*)(const DiagnosticEvent&, void*);
class DiagnosticBus {
 public:
  Status Subscribe(DiagnosticListener listener, void* ctx);
  void Emit(const std::string& type, const std::map<std::string,Value>& payload);
  size_t ListenerCount() const;
 private:
  std::vector<std::pair<DiagnosticListener,void*>> listeners_;
  unsigned depth_ = 0;
};
```

- [ ] **步骤 1：编写失败的测试** `tests/test_diag.cpp`

```cpp
TEST(diag_subscribers_receive_events) // 2 个订阅者都收到，type/payload 一致
TEST(diag_no_subscribers_no_crash)    // 无订阅者 Emit 不崩溃
TEST(diag_reentrant_emit_stops_at_depth_limit) // 订阅者内 Emit，深度达 8 后停止，调用次数 <= 8
```

- [ ] **步骤 2：运行测试验证失败**：预期编译失败（`diag.h` 缺失）。

- [ ] **步骤 3：实现**

`Emit` 用 `depth_` 做重入上限；时间戳只写入事件，绝不参与决策（在 `types.h` 注释中写明）。无异常机制：订阅者必须自行保证不抛；总线不做 try/catch。

- [ ] **步骤 4：运行测试验证通过**：预期 3 个新测试 PASS。

- [ ] **步骤 5：Commit**：`git commit -m "feat: M5 diagnostic bus"`（非 git 则记录跳过）。

---

## 任务 4：图数据结构与剧本加载器

**文件：**
- 创建：`source/core/graph.h`、`source/core/graph.cpp`
- 创建：`tests/test_loader.cpp`；修改：`tests/CMakeLists.txt`

**Interfaces：**

```cpp
struct Node { std::string id, kind, content_raw, fallback_target_id, ending_id;
              std::vector<Effect> entry_effects; };
struct Edge { std::string id, source_id, target_id, mode, label, locked_hint;
              int priority; size_t decl_index;
              const Guard* guard; const Guard* visibility_guard; std::vector<Effect> effects; };
struct EndingRule { std::string ending_id; int priority; size_t decl_index; const Guard* guard; };
struct Graph { std::map<std::string,Node> nodes; std::vector<Edge> edges;
               std::string entry_node_id, global_fallback_target_id;
               std::vector<EndingRule> endings; SymbolTable symbols; };
Status LoadGraph(const std::string& json_text, Graph& out);   // 不抛异常，使用 json::parse(...,false)
```

`SymbolTable`：`std::set<std::string> flags, collections; std::map<std::string,Value> vars;`。`content` 原样保存为序列化字符串，核心不解析。

- [ ] **步骤 1：编写失败的测试** `tests/test_loader.cpp`

```cpp
TEST(loader_parses_minimal_graph) // 1 个 presentation 节点 + 1 条 auto 边 + declarations 可加载
TEST(loader_preserves_opaque_content_semantically) { // content 重新解析后与输入语义相等且键序保持（核心不解析）
TEST(loader_returns_error_on_malformed_json) { // 非法 JSON 返回 Status::InvalidGraph
TEST(loader_rejects_duplicate_ids) { // 重复 node.id / edge.id 返回 Status::InvalidGraph（审查重点）
TEST(loader_decl_index_follows_declaration_order) { // edges/endings 的 decl_index == 数组下标
TEST(loader_missing_optional_fields_default) { // 缺 fallback_target_id/guard/effects 时使用空值
```

- [ ] **步骤 2：运行测试验证失败**：预期编译失败（`graph.h` 缺失）。

- [ ] **步骤 3：实现**

用 `json::parse(content, nullptr, false)`；`is_discarded()` → `InvalidGraph`。`Guard` 用 `std::unique_ptr` 持有后把裸指针存入 `Edge`（`Graph` 内 `std::vector<std::unique_ptr<Guard>> guard_pool_` 保活；实现时把该成员加入 `Graph` 定义）。重复 id 必须先扫一遍再建 map。`decl_index` 用数组下标赋值。

- [ ] **步骤 4：运行测试验证通过**：预期 6 个新测试 PASS。

- [ ] **步骤 5：Commit**：`git commit -m "feat: graph data and script loader"`（非 git 则记录跳过）。

---

## 任务 5：M3 静态图合法性校验器

**文件：**
- 创建：`source/core/validator.h`、`source/core/validator.cpp`
- 创建：`tests/test_validator.cpp`；修改：`tests/CMakeLists.txt`

**Interfaces：**

```cpp
struct ValidationIssue { std::string code, subject, detail; bool error; };
struct ValidationReport { std::vector<ValidationIssue> issues;
                         bool HasError() const;
                         void AddError(const std::string& code, const std::string& subject, const std::string& detail = "");
                         void AddWarning(...); };
ValidationReport ValidateGraph(const Graph& graph);   // 纯函数，不改 graph
```

- [ ] **步骤 1：编写失败的测试** `tests/test_validator.cpp`

```cpp
TEST(validator_accepts_valid_graph) // 合法图 HasError()==false 且无 issue
TEST(validator_missing_entry_node) // code == "MISSING_ENTRY_NODE"
TEST(validator_invalid_fallback_and_edge_targets) // INVALID_FALLBACK_TARGET / INVALID_EDGE_TARGET / INVALID_EDGE_SOURCE
TEST(validator_choice_missing_label) // CHOICE_MISSING_LABEL
TEST(validator_dead_end_non_terminal) // DEAD_END_NON_TERMINAL
TEST(validator_unreachable_node_warning) // UNREACHABLE_NODE 且 error==false
TEST(validator_router_without_fallback_warning) // ROUTER_WITHOUT_FALLBACK 且 error==false
TEST(validator_undeclared_flag_ref_error) // guard/effect 引用 symbols 之外的 flag ⇒ ERROR（审查重点）
```

- [ ] **步骤 2：运行测试验证失败**：预期编译失败（`validator.h` 缺失）。

- [ ] **步骤 3：实现**

按规格 §8 三段检查顺序实现；BFS 从 `entry_node_id` 出发。`validate_guard_refs` 递归检查所有 `StateRef.ns/key` 是否在 `SymbolTable` 中（`context` 命名空间跳过，由运行时写入）。`validate_effects` 检查 op 合法性与 key 声明。每个检查函数 ≤50 行。

- [ ] **步骤 4：运行测试验证通过**：预期 8 个新测试 PASS。

- [ ] **步骤 5：Commit**：`git commit -m "feat: M3 static graph validator"`（非 git 则记录跳过）。

---

## 任务 6：M4 确定性状态机与运行循环

**文件：**
- 修改：`source/core/types.h`（追加 `HistoryEntry`、`ChoiceView`、`StepResult`、`Session`、`SuspendKind`）
- 创建：`source/core/machine.h`、`source/core/machine.cpp`
- 创建：`tests/test_machine.cpp`；修改：`tests/CMakeLists.txt`

**Interfaces：**

```cpp
struct HistoryEntry { std::string edge_id, to_node_id; };
struct ChoiceView { std::string edge_id, label, locked_hint; bool selectable; };
struct StepResult { enum class Kind { NeedAdvance, NeedChoice, Ended } kind;
                    std::string node_id, content_raw, ending_id;
                    std::vector<ChoiceView> choices; State final_state; };
struct Session { const Graph* graph; State state; DiagnosticBus* diag;
                 int silent_steps = 0, max_silent_steps = 64; SuspendKind suspend_kind; };
StepResult StepUntilSuspendOrEnd(Session&);
StepResult SubmitAdvance(Session&);                       // 仅 NeedAdvance 合法
StepResult SubmitPlayerChoice(Session&, const std::string& edge_id); // 仅 NeedChoice 合法
```

- [ ] **步骤 1：编写失败的测试** `tests/test_machine.cpp`

```cpp
TEST(machine_presentation_suspends_for_advance_per_line) // 逐句台词：进入 presentation 返回 NeedAdvance，content_raw 原样
TEST(machine_choice_priority_over_auto) // 有可用 choice + 可用 auto ⇒ NeedChoice，不自动走 auto
TEST(machine_submit_choice_applies_effects_and_advances) // 提交后 effects 生效、history 增长、到达目标
TEST(machine_submit_advance_follows_sorted_auto) // auto 边按 (-priority, decl_index) 取第一条
TEST(machine_router_auto_step_and_silent_limit_fallback) // 自环 router 超过 max_silent_steps ⇒ fallback + 诊断
TEST(machine_all_choices_locked_falls_back_with_diag) // 全锁无 auto ⇒ fallback + fallback_or_circuit_break 诊断（审查重点）
TEST(machine_no_available_exit_falls_back) // 无出边 ⇒ NO_AVAILABLE_EXIT_ON_PRESENTATION + 诊断
TEST(machine_terminal_uses_ending_override) // terminal.ending_id 优先于 ending rules
TEST(machine_terminal_matches_ending_rules) // ending_id 空时按排序匹配首个 guard 为真的规则
TEST(machine_submit_advance_in_wrong_state_returns_error) // suspend_kind 不匹配 ⇒ Ended(kind=Ended, ending_id="error") 或显式 Status 输出
TEST(machine_global_fallback_chain) // 节点无 local fallback 时用 graph.global_fallback_target_id
```

- [ ] **步骤 2：运行测试验证失败**：预期编译失败（`machine.h` 缺失）。

- [ ] **步骤 3：实现**

严格按规格 §9 的 `SortDeterministic` / `TriggerFallback` / `StepUntilSuspendOrEnd` / `EnterPresentation` / `SubmitAdvance` / `SubmitPlayerChoice` / `FinishTerminal`。`SubmitAdvance` 与 `SubmitPlayerChoice` 先校验 `suspend_kind`，不匹配返回错误态。进入节点时应用一次 `entry_effects` 并 emit `node_entered`。`content_raw` 只做字符串拷贝。函数 ≤50 行，超出拆内部辅助函数。

- [ ] **步骤 4：运行测试验证通过**：预期 11 个新测试 PASS，且 T1–T5 全部 PASS。

- [ ] **步骤 5：Commit**：`git commit -m "feat: M4 deterministic narrative state machine"`（非 git 则记录跳过）。

---

## 任务 7：M6 存档、全局鉴赏与回溯

**文件：**
- 创建：`source/core/manager.h`、`source/core/manager.cpp`
- 创建：`tests/test_manager.cpp`；修改：`tests/CMakeLists.txt`

**Interfaces：**

```cpp
class SaveBackend {  // 平台无关接口，由平台层/测试实现
 public:
  virtual ~SaveBackend() {}
  virtual Status Load(const std::string& key, std::string& out) = 0;
  virtual Status Save(const std::string& key, const std::string& data) = 0;
};
struct GlobalState { std::set<std::string> unlocked_endings, seen_cgs, read_nodes; };
struct RewindStore { std::map<size_t,State> snapshots; };
Status RecordCheckpoint(RewindStore&, size_t step_index, const State&);
Status RewindToStep(Session&, const RewindStore&, size_t target_step_index);
Status CommitSlotSave(SaveBackend&, int slot, const Session&);
Status LoadSlotSave(SaveBackend&, int slot, Session&);
Status CommitEndingToGlobal(SaveBackend&, GlobalState&, const std::string& ending_id,
                            const std::set<std::string>& seen_cgs_from_presentation,
                            const std::set<std::string>& read_nodes_from_core);
```

- [ ] **步骤 1：编写失败的测试** `tests/test_manager.cpp`

```cpp
TEST(manager_slot_save_roundtrip) // 内存 SaveBackend：保存-加载后 State 逐字段一致
TEST(manager_rewind_restores_snapshot) // 回溯后 current_node_id 与变量恢复到目标 step
TEST(manager_rewind_does_not_replay_earlier_entry_effects) // 早期节点 entry_effects 只生效一次（用变量计数断言）
TEST(manager_rewind_target_not_found_returns_error) // 不存在的 step ⇒ Status::RewindTargetNotFound
TEST(manager_unknown_rewind_step_after_truncate_returns_error) // 截断后的 step 不可再回溯（审查重点）
TEST(manager_global_merge_keeps_cross_route_data) // 两次不同线的结局/CG/已读合并后全部保留
TEST(manager_rewind_emits_diagnostic) // emit rewind_applied，payload 含 target_step_index/restored_node_id
```

- [ ] **步骤 2：运行测试验证失败**：预期编译失败（`manager.h` 缺失）。

- [ ] **步骤 3：实现**

快照时点固定为「边 effects 已应用、`current_node_id` 已指向目标、目标 `entry_effects` 尚未应用」。`RewindToStep` 恢复快照、清空 `suspend_kind`、截断 history、emit 诊断，再统一调用 `StepUntilSuspendOrEnd`（目标节点恰好应用一次 `entry_effects`）。`read_nodes` 由核心经 `node_entered` 累积；CG 由参数显式传入，核心不解析 `content`。状态序列化用 `json.hpp` 转成字符串交给 `SaveBackend`。

- [ ] **步骤 4：运行测试验证通过**：预期 7 个新测试 PASS。

- [ ] **步骤 5：Commit**：`git commit -m "feat: M6 save rewind and global manager"`（非 git 则记录跳过）。

---

## 任务 8：端到端集成与跨平台语法校验

**文件：**
- 创建：`tests/test_integration.cpp`
- 修改：`tests/CMakeLists.txt`
- 不修改：`source/vn.cpp`、`source/main.cpp`、`Makefile`（本期 Switch 接入不在范围）

- [ ] **步骤 1：编写集成测试** `tests/test_integration.cpp`

```cpp
TEST(integration_full_playthrough_multi_ending) {
  // 用字符串内嵌的完整剧本图：presentation(台词) -> choice(2 支) -> router(条件) -> terminal(2 个结局)
  // 断言：先 NeedAdvance；提交 choice 后按 guard 分流；router 静默步进；terminal 返回指定 ending_id
  // 断言：整场仅一次 entry_effects（用 var 计数），诊断事件序列包含 node_entered/transition_taken
}
```

- [ ] **步骤 2：运行全部测试**

运行：`cmake --build tests/build && tests/build/core_tests`
预期：所有任务测试 PASS，无 skipped。

- [ ] **步骤 3：无平台头与异常语法检查**

运行：
```
findstr /S /I /C:"SDL2" /C:"switch.h" source\core\*.h source\core\*.cpp
```
预期：无输出（若有输出则失败并移除依赖）。

运行：
```
F:\devkitPro\opt\devkitpro\devkitA64\bin\aarch64-none-elf-g++.exe -std=c++11 -fno-exceptions -fno-rtti -Iinclude -Isource -c source\core\*.cpp
```
预期：所有 `.cpp` 编译无错误（只验证语法，不运行）。产物 `.o` 放在临时目录，不提交。

- [ ] **步骤 4：Commit**：`git commit -m "test: integrate full playthrough and cross-compile check"`（非 git 则记录跳过）。

---

## 自检结果

- **规格覆盖度**：§1–§14 全部有对应任务；M1→T1、M2→T2、M3→T5、M4→T6、M5→T3、M6→T7；数据契约→T4；防偏差清单→T6/T7 测试与 T8 集成测试。
- **步骤扫描**：每步都有确切测试名/断言或确切签名与文件；无"适当处理"类空步骤。
- **类型一致性**：`Status`/`Value`/`StateRef`/`Effect`/`Guard`/`Graph`/`StepResult`/`Session` 在 Interfaces 块中统一定义，后续任务只引用不重定义。
- **审查重点**：6 行均已写入对应任务的钉住测试。
- **比例**：计划只锁定接口、取值与测试，未抄写函数体。
