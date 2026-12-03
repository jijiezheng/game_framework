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
               std::vector<Guard> children; Guard* child;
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

