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

