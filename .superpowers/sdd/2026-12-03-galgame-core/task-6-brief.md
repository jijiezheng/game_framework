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

